#pragma once

#include "app/ChoiceCard.h"
#include "app/LaunchRequest.h"
#include "app/RecentSongs.h"
#include "core/AudioEngine.h"
#include "i18n/I18n.h"
#include "ui/NavButton.h"
#include "ui/Widgets.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::app
{
    /** Lo que la pantalla de arranque le pide a la aplicación. */
    struct StartHost
    {
        juce::PropertiesFile& settings;
        std::function<AudioEngine&()> engine;                     // lo enciende si hace falta
        std::function<bool()> programOpen;                        // la ventana principal ya está abierta
        std::function<void (const LaunchRequest&)> launch;
        std::function<void (i18n::Language)> changeLanguage;      // vuelve a crear esta pantalla
        std::function<void()> toolsChanged;
    };

    /** Aparece al abrir el programa (de serie, sí). */
    bool showStartScreen (const juce::PropertiesFile& settings);
    void setShowStartScreen (juce::PropertiesFile& settings, bool show);
    /** Ya se ha pasado por la configuración inicial. */
    bool setupDone (const juce::PropertiesFile& settings);

    /**
        Lo primero que se ve: canciones nuevas y recientes y las herramientas. La primera vez, antes, cuatro preguntas:
        idioma, qué se viene a hacer, de qué programa se viene (atajos y disposición) y con qué suena.
    */
    class StartComponent final : public juce::Component
    {
    public:
        explicit StartComponent (StartHost host, bool runSetup);
        ~StartComponent() override;

        /** Vuelve a leer las canciones y lo que haya cambiado en los ajustes. */
        void refresh();
        void startSetup();
        void showSongs() { showPage (Page::songs); }
        /** Mientras se abre el programa. */
        void setBusy (bool busy);

        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;

    private:
        class SongsPage;
        class ToolsPage;
        class SetupPage;
        enum class Page { songs, tools, setup };

        void showPage (Page page);
        void finishSetup();
        void launch (LaunchRequest request);

        StartHost host;
        Page page = Page::songs;
        bool busy = false;
        std::unique_ptr<SongsPage> songs;
        std::unique_ptr<ToolsPage> toolPage;
        std::unique_ptr<SetupPage> setup;
        std::vector<std::unique_ptr<ui::NavButton>> nav;
        juce::ToggleButton showAtStart;
        ui::IconTextButton enterButton, continueButton;
        juce::Rectangle<int> sideArea, footerArea;
        juce::TooltipWindow tooltips { this, 600 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StartComponent)
    };
}
