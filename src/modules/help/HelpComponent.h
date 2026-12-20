#pragma once

#include "help/HelpDoc.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace amt::modules
{
    /** Los temas de ayuda del programa en el idioma elegido (incluidos en el ejecutable). */
    const std::vector<help::Topic>& helpTopics();

    /**
        Índice en helpTopics() del tema con ese título, en el idioma elegido o en español (los
        dos documentos tienen los mismos temas en el mismo orden). -1 si no existe.
    */
    int helpTopicIndex (const juce::String& title);

    /**
        Página de ayuda: temas a la izquierda, con buscador, y el tema elegido a la derecha.
        La búsqueda no distingue mayúsculas ni tildes, y marca los párrafos donde aparece.
    */
    class HelpComponent final : public juce::Component,
                                private juce::ListBoxModel
    {
    public:
        HelpComponent();
        ~HelpComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Abre un tema por su título (devuelve false si no existe). */
        bool openTopic (const juce::String& title);
        juce::String getCurrentTopic() const;
        void setQuery (const juce::String& query);
        int getNumVisibleTopics() const noexcept { return static_cast<int> (visible.size()); }

    private:
        class TopicView;

        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void selectedRowsChanged (int lastRowSelected) override;

        void refilter();
        void showTopic (int topicIndex);

        std::vector<int> visible;     // índices de helpTopics() que cumplen la búsqueda
        int current = -1;

        juce::Label searchLabel;
        juce::TextEditor search;
        juce::ListBox list { "Temas", this };
        juce::Viewport viewport;
        std::unique_ptr<TopicView> view;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HelpComponent)
    };
}
