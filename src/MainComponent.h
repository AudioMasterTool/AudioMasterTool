#pragma once

#include "ui/MiniPlayer.h"

#include "core/AudioEngine.h"
#include "core/DeviceHub.h"
#include "library/DownloadManager.h"
#include "library/LibraryManager.h"
#include "ui/Help.h"
#include "ui/Icons.h"
#include "ui/NavButton.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace amt
{
    /**
        Ventana principal: barra lateral plegable con los módulos, cabecera de
        página, contenido y barra de estado. La primera página es el inicio,
        con una tarjeta por herramienta.
    */
    class MainComponent final : public juce::Component,
                                private juce::Timer
    {
    public:
        MainComponent (AudioEngine& engine, DeviceHub& devices, library::LibraryManager& library,
                       juce::PropertiesFile& settings, const juce::String& startupError);
        ~MainComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Guarda una captura PNG de cada página (uso de desarrollo: --snapshot <carpeta>). */
        bool saveSnapshots (const juce::File& folder);
        /** Iconos de cada herramienta en PNG (para el manual). */
        bool saveModuleIcons (const juce::File& folder, int size);

        /** Abre la página de ayuda en un tema (vacío = el de la página actual). */
        void showHelp (const juce::String& topic = {});
        ui::HelpBubble& getHelpBubble() noexcept { return helpBubble; }
        juce::Component* getPage (const juce::String& id) const;

        /** Hay trabajo sin guardar (el editor de audio): hay que preguntar antes de salir. */
        bool hasUnsavedWork() const;

    private:
        /** Avisos breves (dispositivo conectado o desconectado) en la esquina superior derecha. */
        class Toast final : public juce::Component,
                            private juce::Timer
        {
        public:
            Toast();
            void show (const juce::String& message, bool positive);
            void paint (juce::Graphics&) override;
            int preferredHeight() const;

        private:
            void timerCallback() override;

            struct Line
            {
                juce::String text;
                bool positive = true;
            };

            std::vector<Line> lines;
            juce::uint32 shownAt = 0;
        };

        struct Module
        {
            juce::String id;
            juce::String title;
            juce::String subtitle;
            ui::Icon icon = ui::Icon::none;
            std::unique_ptr<ui::NavButton>   nav;
            std::unique_ptr<juce::Component> content;
        };

        void addModule (const juce::String& id, const juce::String& title, const juce::String& subtitle,
                        ui::Icon icon, std::unique_ptr<juce::Component> content);
        void showModule (int index);
        int  indexOf (const juce::String& id) const;
        void setSidebarCollapsed (bool collapsed, bool remember = true);
        /** El Estudio aprovecha toda la ventana: sin cabecera y, de serie, con la barra lateral plegada. */
        bool isStudioPage() const { return current >= 0 && modules[static_cast<size_t> (current)].id == "studio"; }
        int  sidebarWidth() const noexcept;
        void timerCallback() override;
        void updateHelpHint();
        static juce::String topicFor (const juce::String& moduleId);

        juce::Rectangle<int> headerArea() const;
        juce::Rectangle<int> statusArea() const;

        AudioEngine& engine;
        DeviceHub& devices;
        library::LibraryManager& libraryManager;
        juce::PropertiesFile& settings;
        Toast toast;
        std::unique_ptr<library::DownloadManager> downloadManager;

        std::vector<Module> modules;
        juce::Component* studioPage = nullptr;
        juce::Component* drumsPage = nullptr;
        juce::Component* aboutPage = nullptr;
        juce::Component* scorePage = nullptr;
        juce::Component* practicePage = nullptr;
        juce::Component* separatorPage = nullptr;
        juce::Component* analysisPage = nullptr;
        juce::Component* masteringPage = nullptr;
        juce::Component* editorPage = nullptr;
        juce::Component* composePage = nullptr;
        juce::Component* tagsPage = nullptr;
        juce::Component* instrumentsPage = nullptr;
        juce::Component* djPage = nullptr;
        juce::Component* helpPage = nullptr;
        int current = -1;
        bool sidebarCollapsed = false;
        bool audioOk = false;
        int clipHoldTicks = 0;          // aviso de saturación visible un par de segundos

        juce::Label statusLabel;
        juce::Label helpHint;
        ui::IconTextButton collapseButton;
        // Barra lateral: con poca altura las filas se encogen y, si aun así no caben, se desplaza
        juce::Viewport navViewport;
        juce::Component navContent;
        ui::IconTextButton helpButton { "Ayuda", ui::Icon::help };
        ui::HelpBubble helpBubble;
        ui::MiniPlayer miniPlayer;

        juce::TooltipWindow tooltips { this, 600 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
