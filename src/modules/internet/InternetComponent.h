#pragma once

#include "media/WebDownloader.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>

namespace amt::modules
{
    /**
        Descargas: baja el audio o el vídeo de una página (YouTube, Vimeo, SoundCloud,
        Bandcamp... con yt-dlp) y saca el audio de los vídeos que ya tienes en el equipo.
        Lo descargado se puede abrir directamente en Práctica o en el Separador.
    */
    class InternetComponent final : public juce::Component,
                                    public juce::FileDragAndDropTarget,
                                    private juce::ListBoxModel
    {
    public:
        explicit InternetComponent (juce::PropertiesFile& settings);
        ~InternetComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        /** Carpeta donde se guarda lo descargado. */
        static juce::File downloadsFolder();

        /** Descarga la dirección escrita (con ventana de progreso). */
        void startDownload();
        /** Saca el audio de un vídeo del equipo (con ventana de progreso). */
        void extractFrom (const juce::File& video);
        /** Instala o actualiza yt-dlp. */
        void installTool();

        juce::StringArray getRecentFiles() const;

        std::function<void (const juce::File&)> onPractice, onSeparate;

    private:
        class Job;

        void refreshToolStatus();
        void addRecent (const juce::File& file);
        void updateButtons();
        media::WebFormat selectedWebFormat() const;
        media::WebFormat selectedExtractFormat() const;
        juce::File selectedFile() const;
        juce::File ffmpegFolder() const;
        void showMessage (const juce::String& title, const juce::String& text, bool warning = false);

        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void selectedRowsChanged (int lastRowSelected) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;

        juce::PropertiesFile& settings;
        juce::String toolVersion;
        bool checkingTool = true;
        bool busy = false;
        juce::Array<juce::File> recent;

        juce::Label titleLabel, webCaption, urlLabel, toolLabel, legalLabel, localCaption, localLabel, listCaption;
        juce::TextEditor urlEditor;
        juce::ComboBox webFormatBox, extractFormatBox;
        juce::TextButton downloadButton, toolButton, extractButton;
        juce::ListBox list { {}, this };
        juce::TextButton practiceButton, separateButton, revealButton, folderButton, forgetButton;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InternetComponent)
    };
}
