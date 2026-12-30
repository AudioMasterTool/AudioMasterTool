#pragma once

#include "library/DownloadManager.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>
#include <vector>

namespace amt::modules
{
    /**
        Catálogo de bibliotecas y plugins gratuitos listos para descargar, con
        su licencia marcada: uso libre, libre citando al autor o con condiciones.
    */
    class ContentComponent final : public juce::Component,
                                   private juce::ChangeListener
    {
    public:
        explicit ContentComponent (library::DownloadManager& downloads);
        ~ContentComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        class Row;

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void rebuild();
        void refresh();
        void setOnlineMode (bool online);
        void runOnlineSearch();
        bool matchesText (const library::ContentItem& item) const;

        library::DownloadManager& downloads;

        juce::Label intro, summary, searchStatus;
        juce::ComboBox filter, kindBox;
        juce::TextEditor searchBox;
        juce::TextButton catalogTab, onlineTab;
        ui::IconTextButton searchButton { "Buscar", ui::Icon::search };
        bool onlineMode = false;
        bool searching = false;
        std::vector<library::ContentItem> searchResults;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
        ui::IconTextButton packButton { "Pack recomendado", ui::Icon::download };
        ui::IconTextButton folderButton { "Abrir carpeta", ui::Icon::folder };
        ui::IconTextButton changeFolderButton { "Cambiar carpeta...", ui::Icon::gear };
        juce::Viewport viewport;
        juce::Component list;
        std::vector<std::unique_ptr<Row>> rows;
        juce::Rectangle<int> legendArea;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ContentComponent)
    };
}
