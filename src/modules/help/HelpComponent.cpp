#include "modules/help/HelpComponent.h"
#include "i18n/I18n.h"

#include "AmtBinaryData.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String u (const std::string& text) { return juce::String::fromUTF8 (text.c_str(), static_cast<int> (text.size())); }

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
        const std::vector<help::Topic>& spanishHelpTopics()
        {
            static const std::vector<help::Topic> topics =
                help::parse (std::string_view (AmtBinary::ayuda_md, static_cast<size_t> (AmtBinary::ayuda_mdSize)));
            return topics;
        }
    }

    const std::vector<help::Topic>& helpTopics()
    {
        // El idioma se elige al arrancar y no cambia con el programa abierto
        static const std::vector<help::Topic> topics = amt::i18n::isEnglish()
            ? help::parse (std::string_view (AmtBinary::helpen_md, static_cast<size_t> (AmtBinary::helpen_mdSize)))
            : spanishHelpTopics();
        return topics;
    }

    int helpTopicIndex (const juce::String& title)
    {
        const auto wanted = title.toStdString();
        const auto& topics = helpTopics();
        for (size_t i = 0; i < topics.size(); ++i)
            if (topics[i].title == wanted)
                return static_cast<int> (i);

        // Título en español (enlaces y temas fijos del programa): mismo orden en los dos documentos
        const auto& spanish = spanishHelpTopics();
        if (spanish.size() == topics.size())
            for (size_t i = 0; i < spanish.size(); ++i)
                if (spanish[i].title == wanted)
                    return static_cast<int> (i);
        return -1;
    }

    // =====================================================================================
    /** Un tema: título y bloques maquetados uno debajo de otro. */
    class HelpComponent::TopicView final : public juce::Component
    {
    public:
        void setTopic (const help::Topic* newTopic, const juce::String& newQuery)
        {
            topic = newTopic;
            query = newQuery.toStdString();
            layoutFor (getWidth());
        }

        void layoutFor (int width)
        {
            blocks.clear();
            if (topic == nullptr || width <= 0)
            {
                setSize (std::max (1, width), 1);
                return;
            }
            const float textWidth = static_cast<float> (width - 2 * margin);
            float y = static_cast<float> (margin);

            {
                juce::AttributedString title;
                title.append (u (topic->title), ui::titleFont (24.0f), ui::Colours::brassLight);
                Laid l;
                l.layout.createLayout (title, textWidth);
                l.y = y;
                blocks.push_back (std::move (l));
                y += blocks.back().layout.getHeight() + 14.0f;
            }

            for (const auto& b : topic->blocks)
            {
                Laid l;
                juce::AttributedString s;
                s.setWordWrap (juce::AttributedString::byWord);
                s.setLineSpacing (3.0f);
                float indent = 0.0f;
                if (b.kind == help::BlockKind::heading)
                {
                    y += 8.0f;
                    appendMarked (s, b.text, 17.0f, ui::Colours::brass, ui::Colours::brass);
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
                l.layout.createLayout (s, textWidth - indent);
                l.x = indent;
                l.y = y;
                l.highlight = ! query.empty() && b.kind != help::BlockKind::heading && help::contains (b.text, query);
                y += l.layout.getHeight() + (b.kind == help::BlockKind::heading ? 6.0f : 8.0f);
                blocks.push_back (std::move (l));
            }
            setSize (width, static_cast<int> (std::ceil (y)) + margin);
            repaint();
        }

        /** El tamaño de letra ha cambiado. */
        void lookAndFeelChanged() override { layoutFor (getWidth()); }

        void paint (juce::Graphics& g) override
        {
            for (const auto& b : blocks)
            {
                const auto area = juce::Rectangle<float> (static_cast<float> (margin) + b.x, b.y,
                                                          b.layout.getWidth(), b.layout.getHeight());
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
            float x = 0.0f, y = 0.0f;
            bool bullet = false, highlight = false;
        };

        static constexpr int margin = 22;
        const help::Topic* topic = nullptr;
        std::string query;
        std::vector<Laid> blocks;
    };

    // =====================================================================================
    HelpComponent::HelpComponent()
    {
        searchLabel.setText (u ("Buscar"), juce::dontSendNotification);
        searchLabel.setFont (ui::makeFont (13.0f, true));
        searchLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        addAndMakeVisible (searchLabel);

        search.setTextToShowWhenEmpty (u ("p. ej. afinar voz, latencia, karaoke..."), ui::Colours::textDim);
        search.setFont (ui::makeFont (15.0f));
        search.onTextChange = [this] { refilter(); };
        search.onEscapeKey = [this] { search.clear(); refilter(); };
        ui::setHelp (search, u ("Buscar en la ayuda\nEscribe una o varias palabras: aparecen los temas que las contienen y se marcan los párrafos donde están. No importan las tildes ni las mayúsculas."));
        addAndMakeVisible (search);

        list.setRowHeight (34);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setOutlineThickness (0);
        ui::setHelp (list, u ("Temas de ayuda\nHaz clic en un tema para leerlo."));
        addAndMakeVisible (list);

        view = std::make_unique<TopicView>();
        viewport.setViewedComponent (view.get(), false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        refilter();
        if (! visible.empty())
            showTopic (visible.front());
    }

    HelpComponent::~HelpComponent()
    {
        viewport.setViewedComponent (nullptr, false);
    }

    void HelpComponent::refilter()
    {
        const auto query = search.getText().toStdString();
        const auto& topics = helpTopics();
        visible.clear();
        for (size_t i = 0; i < topics.size(); ++i)
            if (help::matches (topics[i], query))
                visible.push_back (static_cast<int> (i));
        list.updateContent();

        const auto it = std::find (visible.begin(), visible.end(), current);
        if (it != visible.end())
        {
            list.selectRow (static_cast<int> (it - visible.begin()), true, true);
            showTopic (current);   // vuelve a marcar con la búsqueda nueva
        }
        else if (! visible.empty())
        {
            list.selectRow (0, true, true);
            showTopic (visible.front());
        }
        else
        {
            list.deselectAllRows();
        }
        repaint();
    }

    void HelpComponent::showTopic (int topicIndex)
    {
        const auto& topics = helpTopics();
        if (! juce::isPositiveAndBelow (topicIndex, static_cast<int> (topics.size())))
            return;
        const bool changed = topicIndex != current;
        current = topicIndex;
        view->setSize (viewport.getMaximumVisibleWidth(), 1);
        view->setTopic (&topics[static_cast<size_t> (topicIndex)], search.getText());
        if (changed)
            viewport.setViewPosition (0, 0);
    }

    bool HelpComponent::openTopic (const juce::String& title)
    {
        const int index = helpTopicIndex (title);
        if (index < 0)
            return false;
        if (search.getText().isNotEmpty())
        {
            search.clear();
            refilter();
        }
        const auto it = std::find (visible.begin(), visible.end(), index);
        if (it != visible.end())
            list.selectRow (static_cast<int> (it - visible.begin()), false, true);
        showTopic (index);
        return true;
    }

    juce::String HelpComponent::getCurrentTopic() const
    {
        const auto& topics = helpTopics();
        return juce::isPositiveAndBelow (current, static_cast<int> (topics.size())) ? u (topics[static_cast<size_t> (current)].title)
                                                                                     : juce::String();
    }

    void HelpComponent::setQuery (const juce::String& query)
    {
        search.setText (query, false);
        refilter();
    }

    int HelpComponent::getNumRows()
    {
        return static_cast<int> (visible.size());
    }

    void HelpComponent::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        if (! juce::isPositiveAndBelow (row, static_cast<int> (visible.size())))
            return;
        const auto& topic = helpTopics()[static_cast<size_t> (visible[static_cast<size_t> (row)])];
        auto area = juce::Rectangle<int> (width, height).reduced (4, 2);
        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.22f));
            g.fillRoundedRectangle (area.toFloat(), 5.0f);
            g.setColour (ui::Colours::brass);
            g.fillRect (area.getX(), area.getY() + 6, 3, area.getHeight() - 12);
        }
        g.setColour (selected ? ui::Colours::brassLight : ui::Colours::text);
        g.setFont (ui::makeFont (14.5f, selected));
        g.drawFittedText (u (topic.title), area.reduced (12, 0), juce::Justification::centredLeft, 1, 0.8f);
    }

    void HelpComponent::selectedRowsChanged (int lastRowSelected)
    {
        if (juce::isPositiveAndBelow (lastRowSelected, static_cast<int> (visible.size())))
            showTopic (visible[static_cast<size_t> (lastRowSelected)]);
    }

    void HelpComponent::paint (juce::Graphics& g)
    {
        auto area = getLocalBounds().reduced (24, 16);
        ui::drawPlate (g, area.removeFromLeft (270).toFloat(), true, 10.0f);
        area.removeFromLeft (16);
        ui::drawPlate (g, area.toFloat(), true, 10.0f);
        if (visible.empty())
        {
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (14.0f));
            g.drawFittedText (u ("Nada coincide con la búsqueda."), getLocalBounds().reduced (24, 16).removeFromLeft (270).reduced (16, 70),
                              juce::Justification::centredTop, 3);
        }
    }

    void HelpComponent::resized()
    {
        auto area = getLocalBounds().reduced (24, 16);
        auto left = area.removeFromLeft (270).reduced (14);
        searchLabel.setBounds (left.removeFromTop (20));
        search.setBounds (left.removeFromTop (32));
        left.removeFromTop (10);
        list.setBounds (left);
        area.removeFromLeft (16);
        viewport.setBounds (area.reduced (6, 10));
        view->layoutFor (viewport.getMaximumVisibleWidth());
    }
}
