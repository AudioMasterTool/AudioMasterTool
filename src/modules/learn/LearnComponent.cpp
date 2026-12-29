#include "modules/learn/LearnComponent.h"
#include "i18n/I18n.h"

#include "AmtBinaryData.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <map>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String u (const std::string& text) { return juce::String::fromUTF8 (text.c_str(), static_cast<int> (text.size())); }

        constexpr const char* progressKey = "learn.learned";
        constexpr const char* lastKey = "learn.last";
        constexpr const char* deeperKey = "learn.deeper";

        /** Nombre de cada herramienta para los botones de las prácticas. */
        juce::String toolTitle (const std::string& id)
        {
            static const std::map<std::string, const char*> names {
                { "home", "Inicio" }, { "studio", "Estudio" }, { "drums", "Caja de ritmos" }, { "score", "Partituras" },
                { "practice", "Práctica" }, { "analysis", "Analizar" }, { "mastering", "Masterizar" },
                { "compose", "Composición" }, { "editor", "Editor de audio" }, { "dj", "Mesa de DJ" },
                { "tags", "Etiquetas" }, { "separator", "Separar pistas" }, { "internet", "Descargas" },
                { "instruments", "Instrumentos" }, { "content", "Biblioteca" }, { "metronome", "Metrónomo" },
                { "tuner", "Afinador" }, { "converter", "Conversor" }, { "devices", "Dispositivos" },
                { "audio", "Ajustes" }, { "about", "Acerca de" }, { "help", "Ayuda" },
            };
            const auto it = names.find (id);
            return it != names.end() ? u (it->second) : u (id);
        }

        /** Texto con **negrita** a un AttributedString. */
        void appendMarked (juce::AttributedString& s, const std::string& text, float size, juce::Colour colour, juce::Colour boldColour)
        {
            bool bold = false;
            size_t start = 0;
            for (size_t i = 0; i <= text.size(); ++i)
            {
                const bool mark = i + 1 < text.size() && text[i] == '*' && text[i + 1] == '*';
                if (mark || i == text.size())
                {
                    if (i > start)
                        s.append (u (text.substr (start, i - start)), ui::makeFont (size, bold), bold ? boldColour : colour);
                    if (mark)
                    {
                        bold = ! bold;
                        ++i;
                        start = i + 1;
                    }
                }
            }
        }
    }

    namespace
    {
        const std::vector<help::Topic>& spanishLessons()
        {
            static const std::vector<help::Topic> lessons =
                help::parse (std::string_view (AmtBinary::aprender_md, static_cast<size_t> (AmtBinary::aprender_mdSize)));
            return lessons;
        }
    }

    const std::vector<help::Topic>& learnLessons()
    {
        // El idioma se elige al arrancar y no cambia con el programa abierto
        static const std::vector<help::Topic> lessons = amt::i18n::isEnglish()
            ? help::parse (std::string_view (AmtBinary::learnen_md, static_cast<size_t> (AmtBinary::learnen_mdSize)))
            : spanishLessons();
        return lessons;
    }

    juce::String lessonKey (int index)
    {
        const auto& lessons = learnLessons();
        const auto& spanish = spanishLessons();
        if (! juce::isPositiveAndBelow (index, static_cast<int> (lessons.size())))
            return {};
        const auto& source = spanish.size() == lessons.size() ? spanish : lessons;
        const auto& title = source[static_cast<size_t> (index)].title;
        return juce::String::fromUTF8 (title.c_str(), static_cast<int> (title.size()));
    }

    // =====================================================================================
    /** Una lección: título, texto y prácticas (con su botón) maquetados uno debajo de otro. */
    class LearnComponent::LessonView final : public juce::Component
    {
    public:
        explicit LessonView (LearnComponent& o) : owner (o) {}

        void setLesson (const help::Topic* newLesson, bool learnedNow, const juce::String& newQuery)
        {
            lesson = newLesson;
            learned = learnedNow;
            query = newQuery.toStdString();
            layoutFor (getWidth());
        }

        void layoutFor (int width)
        {
            blocks.clear();
            buttons.clear();
            if (lesson == nullptr || width <= 0)
            {
                setSize (std::max (1, width), 1);
                return;
            }
            const float textWidth = static_cast<float> (width - 2 * margin);
            float y = static_cast<float> (margin);
            const bool section = help::isSectionTitle (lesson->title);

            {
                juce::AttributedString title;
                title.append (u (lesson->title), ui::titleFont (section ? 26.0f : 23.0f), ui::Colours::brassLight);
                if (learned)
                    title.append (u ("   · aprendida"), ui::makeFont (14.0f, true), ui::Colours::good);
                Laid l;
                l.layout.createLayout (title, textWidth);
                l.y = y;
                blocks.push_back (std::move (l));
                y += blocks.back().layout.getHeight() + 14.0f;
            }

            // «Para saber más»: plegado salvo que se haya abierto o la búsqueda encuentre algo dentro
            const auto deeper = help::deeperRange (*lesson);
            bool deeperMatches = false;
            for (size_t i = deeper.first + 1; i < deeper.second && ! query.empty(); ++i)
                deeperMatches = deeperMatches || help::contains (lesson->blocks[i].text, query);
            const bool showDeeper = owner.deeperOpen || deeperMatches;

            for (size_t index = 0; index < lesson->blocks.size(); ++index)
            {
                const auto& b = lesson->blocks[index];
                const bool inDeeper = index > deeper.first && index < deeper.second;
                if (inDeeper && ! showDeeper)
                    continue;
                if (deeper.second > deeper.first && index == deeper.first)
                {
                    // Cabecera plegable del apartado avanzado
                    y += 10.0f;
                    auto toggle = std::make_unique<juce::TextButton> ((showDeeper ? juce::String::fromUTF8 ("\xe2\x96\xbe  ") : juce::String::fromUTF8 ("\xe2\x96\xb8  "))
                                                                      + u (b.text) + u (" · nivel avanzado"));
                    toggle->setTooltip (showDeeper ? u ("Plegar el apartado avanzado") : u ("Desplegar el apartado avanzado: más detalle, valores concretos y el porqué de cada cosa"));
                    toggle->onClick = [this]
                    {
                        owner.deeperOpen = ! owner.deeperOpen;
                        owner.settings.setValue (deeperKey, owner.deeperOpen);
                        // Se vuelve a maquetar después: hacerlo aquí borraría este mismo botón mientras se pulsa
                        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<LessonView> (this)]
                        {
                            if (safe == nullptr)
                                return;
                            const auto keep = safe->owner.viewport.getViewPositionY();
                            safe->layoutFor (safe->getWidth());
                            safe->owner.viewport.setViewPosition (0, keep);
                        });
                    };
                    toggle->setBounds (juce::Rectangle<int> (margin, static_cast<int> (y), std::min (width - 2 * margin, 420), 34));
                    addAndMakeVisible (*toggle);
                    buttons.push_back (std::move (toggle));
                    y += 34.0f + (showDeeper ? 12.0f : 10.0f);
                    deeperTop = y - 6.0f;
                    continue;
                }
                Laid l;
                l.deeper = inDeeper;
                juce::AttributedString s;
                s.setWordWrap (juce::AttributedString::byWord);
                s.setLineSpacing (3.0f);
                float indent = 0.0f, rightSpace = 0.0f;
                if (const auto practice = help::practiceOf (b))
                {
                    // Recuadro de práctica con su botón a la derecha
                    l.practice = true;
                    indent = 14.0f;
                    rightSpace = 170.0f;
                    appendMarked (s, practice->text, 15.0f, ui::Colours::text, ui::Colours::brassLight);
                    auto button = std::make_unique<juce::TextButton> (practice->isHelpTopic() ? u ("Leer en la Ayuda")
                                                                                               : u ("Abrir ") + toolTitle (practice->target));
                    const auto target = practice->target;
                    const bool helpTopic = practice->isHelpTopic();
                    const auto topic = practice->helpTopic();
                    button->onClick = [this, target, helpTopic, topic]
                    {
                        if (helpTopic && owner.onOpenHelp)
                            owner.onOpenHelp (u (topic));
                        else if (! helpTopic && owner.onOpenTool)
                            owner.onOpenTool (u (target));
                    };
                    if (! helpTopic)
                        ui::setPrimary (*button);
                    addAndMakeVisible (*button);
                    l.button = button.get();
                    buttons.push_back (std::move (button));
                }
                else if (b.kind == help::BlockKind::heading)
                {
                    y += 8.0f;
                    const bool practiceHeading = help::isPracticeHeading (b.text);
                    appendMarked (s, b.text, 17.0f, practiceHeading ? ui::Colours::amber : ui::Colours::brass, ui::Colours::brass);
                }
                else
                {
                    if (b.kind == help::BlockKind::bullet)
                    {
                        indent = 18.0f;
                        l.bullet = true;
                    }
                    appendMarked (s, b.text, 15.0f, ui::Colours::text, ui::Colours::brassLight);
                }
                l.layout.createLayout (s, std::max (120.0f, textWidth - indent - rightSpace - (l.practice ? 14.0f : 0.0f)));
                l.x = indent;
                l.y = y + (l.practice ? 10.0f : 0.0f);
                l.highlight = ! query.empty() && b.kind != help::BlockKind::heading && help::contains (b.text, query);
                const float height = l.practice ? std::max (l.layout.getHeight() + 20.0f, 52.0f) : l.layout.getHeight();
                if (l.practice)
                    l.y = y + (height - l.layout.getHeight()) * 0.5f;
                if (l.button != nullptr)
                    l.button->setBounds (juce::Rectangle<int> (width - margin - 160, static_cast<int> (y + height * 0.5f) - 16, 150, 32));
                l.boxHeight = height;
                l.boxY = y;
                y += height + (b.kind == help::BlockKind::heading ? 6.0f : l.practice ? 10.0f : 8.0f);
                blocks.push_back (std::move (l));
                if (inDeeper && index + 1 == deeper.second)
                {
                    deeperBottom = y;
                    y += 8.0f;
                }
            }
            if (! showDeeper || deeper.second <= deeper.first)
                deeperTop = deeperBottom = 0.0f;
            setSize (width, static_cast<int> (std::ceil (y)) + margin);
            repaint();
        }

        /** El tamaño de letra ha cambiado. */
        void lookAndFeelChanged() override { layoutFor (getWidth()); }

        void paint (juce::Graphics& g) override
        {
            if (deeperBottom > deeperTop)
            {
                // Fondo del apartado avanzado: se distingue del texto principal
                const auto box = juce::Rectangle<float> (static_cast<float> (margin) - 8.0f, deeperTop,
                                                         static_cast<float> (getWidth() - 2 * margin) + 16.0f, deeperBottom - deeperTop);
                g.setColour (ui::Colours::brass.withAlpha (0.06f));
                g.fillRoundedRectangle (box, 6.0f);
                g.setColour (ui::Colours::brass.withAlpha (0.45f));
                g.fillRect (box.withWidth (3.0f).reduced (0.0f, 6.0f));
            }
            for (const auto& b : blocks)
            {
                const auto area = juce::Rectangle<float> (static_cast<float> (margin) + b.x, b.y,
                                                          b.layout.getWidth(), b.layout.getHeight());
                if (b.practice)
                {
                    const auto box = juce::Rectangle<float> (static_cast<float> (margin), b.boxY,
                                                             static_cast<float> (getWidth() - 2 * margin), b.boxHeight);
                    g.setColour (ui::Colours::amber.withAlpha (0.08f));
                    g.fillRoundedRectangle (box, 6.0f);
                    g.setColour (ui::Colours::amber.withAlpha (0.55f));
                    g.fillRect (box.withWidth (3.0f).reduced (0.0f, 6.0f));
                    g.setColour (ui::Colours::amber.withAlpha (0.3f));
                    g.drawRoundedRectangle (box, 6.0f, 1.0f);
                }
                if (b.highlight)
                {
                    g.setColour (ui::Colours::amber.withAlpha (0.14f));
                    g.fillRoundedRectangle (area.expanded (6.0f, 3.0f).withLeft (static_cast<float> (margin) - 4.0f), 4.0f);
                }
                if (b.bullet)
                {
                    g.setColour (ui::Colours::brass);
                    const auto line = b.layout.getNumLines() > 0 ? b.layout.getLine (0).lineOrigin.y : 12.0f;
                    g.fillEllipse (static_cast<float> (margin) + 4.0f, b.y + line - 7.0f, 6.0f, 6.0f);
                }
                b.layout.draw (g, area);
            }
        }

    private:
        struct Laid
        {
            juce::TextLayout layout;
            float x = 0.0f, y = 0.0f, boxY = 0.0f, boxHeight = 0.0f;
            bool bullet = false, highlight = false, practice = false, deeper = false;
            juce::TextButton* button = nullptr;
        };

        static constexpr int margin = 22;
        LearnComponent& owner;
        const help::Topic* lesson = nullptr;
        bool learned = false;
        std::string query;
        float deeperTop = 0.0f, deeperBottom = 0.0f;
        std::vector<Laid> blocks;
        std::vector<std::unique_ptr<juce::TextButton>> buttons;
    };

    // =====================================================================================
    LearnComponent::LearnComponent (juce::PropertiesFile& s) : settings (s)
    {
        deeperOpen = settings.getBoolValue (deeperKey, false);
        learned.addTokens (settings.getValue (progressKey), "\n", {});
        learned.removeEmptyStrings();

        progressLabel.setFont (ui::makeFont (13.5f, true));
        progressLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        addAndMakeVisible (progressLabel);

        search.setTextToShowWhenEmpty (u ("Buscar: compresor, LUFS, voz..."), ui::Colours::textDim);
        search.setFont (ui::makeFont (15.0f));
        search.onTextChange = [this] { refilter(); };
        search.onEscapeKey = [this] { search.clear(); refilter(); };
        ui::setHelp (search, u ("Buscar en el curso\nEscribe una o varias palabras: aparecen las lecciones que las contienen y se marcan los párrafos. No importan las tildes ni las mayúsculas."));
        addAndMakeVisible (search);

        list.setRowHeight (30);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setOutlineThickness (0);
        ui::setHelp (list, u ("Lecciones\nEl curso va por bloques, de los fundamentos a publicar. Las aprendidas llevan una marca verde."));
        addAndMakeVisible (list);

        view = std::make_unique<LessonView> (*this);
        viewport.setViewedComponent (view.get(), false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        previousButton.setButtonText (u ("< Anterior"));
        previousButton.onClick = [this] { step (-1); };
        nextButton.setButtonText (u ("Siguiente >"));
        nextButton.onClick = [this] { step (1); };
        learnedButton.onClick = [this] { toggleLearned(); };
        ui::setHelp (learnedButton, u ("Marcar como aprendida\nCuando entiendas la lección y hayas hecho la práctica, márcala. El progreso se guarda."));
        for (auto* b : { &previousButton, &learnedButton, &nextButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        // Leer la última lección ANTES de refilter(): refilter() muestra la primera y la guardaría encima.
        const auto lastLesson = settings.getValue (lastKey);
        refilter();
        if (! openLesson (lastLesson) && ! visible.empty())
            showLesson (visible.front());
    }

    LearnComponent::~LearnComponent()
    {
        viewport.setViewedComponent (nullptr, false);
    }

    int LearnComponent::getNumLessons() const noexcept
    {
        int n = 0;
        for (const auto& l : learnLessons())
            if (! help::isSectionTitle (l.title))
                ++n;
        return n;
    }

    int LearnComponent::getNumLearned() const noexcept
    {
        int n = 0;
        const auto& lessons = learnLessons();
        for (int i = 0; i < static_cast<int> (lessons.size()); ++i)
            if (! help::isSectionTitle (lessons[static_cast<size_t> (i)].title) && learned.contains (lessonKey (i)))
                ++n;
        return n;
    }

    bool LearnComponent::isLearned (int index) const
    {
        const auto& lessons = learnLessons();
        return juce::isPositiveAndBelow (index, static_cast<int> (lessons.size()))
            && learned.contains (lessonKey (index));
    }

    void LearnComponent::saveProgress()
    {
        settings.setValue (progressKey, learned.joinIntoString ("\n"));
    }

    void LearnComponent::refilter()
    {
        const auto query = search.getText().toStdString();
        const auto& lessons = learnLessons();
        visible.clear();
        for (size_t i = 0; i < lessons.size(); ++i)
            if (help::matches (lessons[i], query))
                visible.push_back (static_cast<int> (i));
        list.updateContent();

        const auto it = std::find (visible.begin(), visible.end(), current);
        if (it != visible.end())
        {
            list.selectRow (static_cast<int> (it - visible.begin()), true, true);
            showLesson (current);
        }
        else if (! visible.empty())
        {
            list.selectRow (0, true, true);
            showLesson (visible.front());
        }
        else
            list.deselectAllRows();
        repaint();
    }

    void LearnComponent::showLesson (int index)
    {
        const auto& lessons = learnLessons();
        if (! juce::isPositiveAndBelow (index, static_cast<int> (lessons.size())))
            return;
        const bool changed = index != current;
        current = index;
        settings.setValue (lastKey, lessonKey (index));
        view->setSize (viewport.getMaximumVisibleWidth(), 1);
        view->setLesson (&lessons[static_cast<size_t> (index)], isLearned (index), search.getText());
        if (changed)
            viewport.setViewPosition (0, 0);
        updateButtons();
    }

    void LearnComponent::step (int direction)
    {
        const auto& lessons = learnLessons();
        const int next = current + direction;
        if (! juce::isPositiveAndBelow (next, static_cast<int> (lessons.size())))
            return;
        if (search.getText().isNotEmpty())
        {
            search.clear();
            refilter();
        }
        openLesson (u (lessons[static_cast<size_t> (next)].title));
    }

    void LearnComponent::toggleLearned()
    {
        const auto& lessons = learnLessons();
        if (! juce::isPositiveAndBelow (current, static_cast<int> (lessons.size())))
            return;
        const auto title = lessonKey (current);
        if (learned.contains (title))
            learned.removeString (title);
        else
            learned.add (title);
        saveProgress();
        showLesson (current);
        list.repaint();
        repaint();
    }

    void LearnComponent::updateButtons()
    {
        const auto& lessons = learnLessons();
        const int n = static_cast<int> (lessons.size());
        previousButton.setEnabled (current > 0);
        nextButton.setEnabled (current >= 0 && current < n - 1);
        const bool section = juce::isPositiveAndBelow (current, n) && help::isSectionTitle (lessons[static_cast<size_t> (current)].title);
        learnedButton.setVisible (! section);
        const bool done = isLearned (current);
        learnedButton.setButtonText (done ? u ("Aprendida (quitar la marca)") : u ("Marcar como aprendida"));
        if (done)
            learnedButton.setColour (juce::TextButton::buttonColourId, ui::Colours::good.withAlpha (0.55f));
        else
            learnedButton.removeColour (juce::TextButton::buttonColourId);
        progressLabel.setText (u ("Progreso: ") + juce::String (getNumLearned()) + u (" de ") + juce::String (getNumLessons()) + u (" lecciones"),
                               juce::dontSendNotification);
    }

    bool LearnComponent::openLesson (const juce::String& title)
    {
        if (title.isEmpty())
            return false;
        const auto& lessons = learnLessons();
        for (size_t i = 0; i < lessons.size(); ++i)
        {
            if (u (lessons[i].title) != title && lessonKey (static_cast<int> (i)) != title)
                continue;
            if (std::find (visible.begin(), visible.end(), static_cast<int> (i)) == visible.end() && search.getText().isNotEmpty())
            {
                search.clear();
                refilter();
            }
            const auto it = std::find (visible.begin(), visible.end(), static_cast<int> (i));
            if (it != visible.end())
            {
                list.selectRow (static_cast<int> (it - visible.begin()), false, true);
                list.scrollToEnsureRowIsOnscreen (static_cast<int> (it - visible.begin()));
            }
            showLesson (static_cast<int> (i));
            return true;
        }
        return false;
    }

    juce::String LearnComponent::getCurrentLesson() const
    {
        const auto& lessons = learnLessons();
        return juce::isPositiveAndBelow (current, static_cast<int> (lessons.size())) ? u (lessons[static_cast<size_t> (current)].title)
                                                                                      : juce::String();
    }

    int LearnComponent::getNumRows()
    {
        return static_cast<int> (visible.size());
    }

    void LearnComponent::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        if (! juce::isPositiveAndBelow (row, static_cast<int> (visible.size())))
            return;
        const int index = visible[static_cast<size_t> (row)];
        const auto& lesson = learnLessons()[static_cast<size_t> (index)];
        const bool section = help::isSectionTitle (lesson.title);
        auto area = juce::Rectangle<int> (width, height).reduced (4, 1);
        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.22f));
            g.fillRoundedRectangle (area.toFloat(), 5.0f);
            g.setColour (ui::Colours::brass);
            g.fillRect (area.getX(), area.getY() + 6, 3, area.getHeight() - 12);
        }
        auto text = area.reduced (section ? 10 : 24, 0);
        if (! section)
        {
            // Marca de aprendida
            const auto mark = juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ static_cast<float> (area.getX()) + 14.0f, static_cast<float> (area.getCentreY()) });
            if (isLearned (index))
            {
                g.setColour (ui::Colours::good);
                g.fillEllipse (mark);
                juce::Path tick;
                tick.startNewSubPath (mark.getX() + 3.0f, mark.getCentreY());
                tick.lineTo (mark.getX() + 5.2f, mark.getBottom() - 3.0f);
                tick.lineTo (mark.getRight() - 2.6f, mark.getY() + 3.0f);
                g.setColour (ui::Colours::panel);
                g.strokePath (tick, juce::PathStrokeType (1.6f));
            }
            else
            {
                g.setColour (ui::Colours::textDim.withAlpha (0.6f));
                g.drawEllipse (mark.reduced (0.5f), 1.0f);
            }
        }
        g.setColour (section ? ui::Colours::brass : selected ? ui::Colours::brassLight : ui::Colours::text);
        g.setFont (section ? ui::makeFont (13.0f, true).withExtraKerningFactor (0.04f) : ui::makeFont (14.0f, selected));
        g.drawFittedText (section ? u (lesson.title).toUpperCase() : u (lesson.title), text, juce::Justification::centredLeft, 1, 0.75f);
    }

    void LearnComponent::selectedRowsChanged (int lastRowSelected)
    {
        if (juce::isPositiveAndBelow (lastRowSelected, static_cast<int> (visible.size())))
            showLesson (visible[static_cast<size_t> (lastRowSelected)]);
    }

    void LearnComponent::paint (juce::Graphics& g)
    {
        auto area = getLocalBounds().reduced (24, 16);
        auto left = area.removeFromLeft (300);
        ui::drawPlate (g, left.toFloat(), true, 10.0f);
        area.removeFromLeft (16);
        ui::drawPlate (g, area.toFloat(), true, 10.0f);

        // Barra de progreso bajo el texto
        const auto bar = progressLabel.getBounds().translated (0, progressLabel.getHeight() + 2).withHeight (6).toFloat();
        g.setColour (ui::Colours::recess);
        g.fillRoundedRectangle (bar, 3.0f);
        const int total = getNumLessons();
        if (total > 0)
        {
            g.setColour (ui::Colours::good);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * static_cast<float> (getNumLearned()) / static_cast<float> (total)), 3.0f);
        }
        if (visible.empty())
        {
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (14.0f));
            g.drawFittedText (u ("Ninguna lección coincide con la búsqueda."), left.reduced (16, 110), juce::Justification::centredTop, 3);
        }
    }

    void LearnComponent::resized()
    {
        auto area = getLocalBounds().reduced (24, 16);
        auto left = area.removeFromLeft (300).reduced (14);
        progressLabel.setBounds (left.removeFromTop (20));
        left.removeFromTop (14);
        search.setBounds (left.removeFromTop (32));
        left.removeFromTop (8);
        list.setBounds (left);
        if (const int row = list.getSelectedRow(); row >= 0)
            list.scrollToEnsureRowIsOnscreen (row);
        area.removeFromLeft (16);
        auto inner = area.reduced (6, 10);
        auto buttons = inner.removeFromBottom (36).reduced (16, 2);
        previousButton.setBounds (buttons.removeFromLeft (130));
        nextButton.setBounds (buttons.removeFromRight (130));
        learnedButton.setBounds (buttons.withSizeKeepingCentre (std::min (240, buttons.getWidth()), buttons.getHeight()));
        inner.removeFromBottom (6);
        viewport.setBounds (inner);
        view->layoutFor (viewport.getMaximumVisibleWidth());
    }
}
