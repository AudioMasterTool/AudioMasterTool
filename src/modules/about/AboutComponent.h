#pragma once

#include "update/Updater.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <atomic>
#include <functional>
#include <memory>

namespace amt::modules
{
    /** Versión, licencias, carpetas de datos y actualizaciones. */
    class AboutComponent final : public juce::Component
    {
    public:
        explicit AboutComponent (juce::PropertiesFile& settings);
        ~AboutComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Se llama (hilo de interfaz) si la comprobación automática encuentra una versión nueva. */
        std::function<void (const juce::String& message)> onUpdateAvailable;

        /** «Informar de un error»: abre la ventana del informe. */
        std::function<void()> onReportError;

        /** Comprobación automática al arrancar (como mucho una vez al día, si está activada). */
        void autoCheck();

    private:
        void check (bool automatic);
        void install();
        void showResult (const update::CheckOutcome& outcome);
        /** Descarga y prepara la versión en segundo plano; se instala al cerrar el programa. */
        void downloadInBackground();

        juce::PropertiesFile& settings;
        juce::Label title, versionLabel, statusLabel, notesCaption, dataCaption;
        juce::TextEditor notes;
        juce::ToggleButton autoToggle, autoInstallToggle;
        ui::IconTextButton checkButton { "Buscar actualizaciones", ui::Icon::refresh };
        ui::IconTextButton installButton { "Descargar e instalar", ui::Icon::download };
        ui::IconTextButton pageButton { {}, ui::Icon::window };
        ui::IconTextButton licencesButton { {}, ui::Icon::library };
        ui::IconTextButton settingsFolderButton { {}, ui::Icon::folder };
        ui::IconTextButton documentsFolderButton { {}, ui::Icon::folder };
        ui::IconTextButton reportButton { {}, ui::Icon::help };

        update::ReleaseInfo latest;
        bool hasUpdate = false;
        bool busy = false;
        juce::File pendingUpdate;                 // preparada: se instala al cerrar
        bool installerLaunched = false;
        std::shared_ptr<std::atomic<bool>> cancelDownload = std::make_shared<std::atomic<bool>> (false);
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
        juce::Rectangle<int> headerArea, updateArea, dataArea;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AboutComponent)
    };
}
