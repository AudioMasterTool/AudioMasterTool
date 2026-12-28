#include "modules/settings/AudioSettingsComponent.h"

#include "app/Shell.h"
#include "app/StartComponent.h"
#include "core/Restart.h"
#include "keys/ShortcutsPanel.h"
#include "i18n/LanguageSetup.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    AudioSettingsComponent::AudioSettingsComponent (AudioEngine& engine, juce::PropertiesFile& s)
        : settings (s),
          selector (engine.getDeviceManager(),
                    0, 16,  // entradas mín/máx (interfaces con varias entradas para instrumentos)
                    0, 8,   // salidas mín/máx (las 3-4, para los auriculares de la mesa de DJ)
                    false,  // MIDI de entrada (se gestiona en «Dispositivos»)
                    false,  // MIDI de salida
                    true,   // canales como pares estéreo
                    false)  // mostrar opciones avanzadas sin botón
    {
        // Idioma: los nombres de cada idioma van en ese idioma (así se encuentran sin entender el otro)
        ui::styleCaption (languageCaption, juce::String::fromUTF8 ("Idioma · Language"));
        addAndMakeVisible (languageCaption);
        languageBox.addItem (juce::String::fromUTF8 ("Español"), 1);
        languageBox.addItem ("English", 2);
        languageBox.setSelectedId (i18n::savedLanguage (&settings) == i18n::Language::english ? 2 : 1, juce::dontSendNotification);
        languageBox.onChange = [this] { languageChanged(); };
        addAndMakeVisible (languageBox);
        restartButton.setButtonText (ui::utf8 ("Reiniciar ahora"));
        restartButton.setTooltip (ui::utf8 ("Cierra el programa (avisa si hay cambios sin guardar) y lo vuelve a abrir en el idioma elegido"));
        restartButton.onClick = [] { requestRestart(); juce::JUCEApplication::getInstance()->systemRequestedQuit(); };
        addChildComponent (restartButton);
        languageNote.setFont (ui::makeFont (13.5f));
        languageNote.setColour (juce::Label::textColourId, ui::Colours::textDim);
        addAndMakeVisible (languageNote);
        languageChanged();

        ui::styleCaption (startCaption, "Arranque y atajos");
        addAndMakeVisible (startCaption);
        startToggle.setButtonText (ui::utf8 ("Pantalla de arranque"));
        startToggle.setTooltip (ui::utf8 ("Al abrir el programa, elegir una canción o una herramienta. Sin ella, se abre donde lo dejaste"));
        startToggle.onClick = [this] { app::setShowStartScreen (settings, startToggle.getToggleState()); };
        addAndMakeVisible (startToggle);
        shortcutsButton.setButtonText (ui::utf8 ("Atajos de teclado..."));
        shortcutsButton.setTooltip (ui::utf8 ("Ver y cambiar las teclas, o poner las de otro programa"));
        shortcutsButton.onClick = [] { keys::ShortcutsPanel::showWindow ("studio"); };
        toolsButton.setButtonText (ui::utf8 ("Elegir herramientas..."));
        toolsButton.setTooltip (ui::utf8 ("Qué herramientas se ven en el programa"));
        toolsButton.onClick = [this] { app::shell().chooseTools (this); };
        setupButton.setButtonText (ui::utf8 ("Configuración inicial..."));
        setupButton.setTooltip (ui::utf8 ("Las preguntas de la primera vez: qué vas a hacer, qué programa conoces y el sonido"));
        setupButton.onClick = [] { app::shell().runSetup(); };
        for (auto* b : { &shortcutsButton, &toolsButton, &setupButton })
            addAndMakeVisible (*b);
        visibilityChanged();

        help.setText (ui::utf8 ("• Usa \"Windows Audio\" (WASAPI). El modo \"Exclusive\" da menos latencia, pero bloquea la tarjeta para otros programas.\n• Un búfer de 128–256 muestras es un buen equilibrio. Si oyes cortes o chasquidos, súbelo.\n• Para el afinador activa la entrada donde esté conectado el micrófono o la guitarra.\n• Si el afinador no recibe señal: Configuración de Windows > Privacidad y seguridad > Micrófono > permitir que las aplicaciones de escritorio accedan al micrófono."),
                      juce::dontSendNotification);
        help.setFont (ui::makeFont (14.5f));
        help.setColour (juce::Label::textColourId, ui::Colours::textDim);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);

        selector.setItemHeight (28);
        viewport.setViewedComponent (&selector, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
    }

    void AudioSettingsComponent::languageChanged()
    {
        const auto chosen = languageBox.getSelectedId() == 2 ? i18n::Language::english : i18n::Language::spanish;
        settings.setValue (i18n::languageSettingKey, juce::String (i18n::languageCode (chosen)));
        settings.saveIfNeeded();
        const bool pending = chosen != i18n::getLanguage();
        restartButton.setVisible (pending);
        // El aviso, en el idioma elegido: quien lo cambia puede no entender el actual
        languageNote.setText (! pending ? ui::utf8 ("Idioma de los menús, la ayuda y el curso.")
                                        : chosen == i18n::Language::english
                                              ? juce::String ("The new language is applied when the program restarts.")
                                              : juce::String::fromUTF8 ("El idioma nuevo se aplica al reiniciar el programa."),
                              juce::dontSendNotification);
        resized();
    }

    void AudioSettingsComponent::visibilityChanged()
    {
        // Se cambia también desde la propia pantalla de arranque
        startToggle.setToggleState (app::showStartScreen (settings), juce::dontSendNotification);
    }

    void AudioSettingsComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, languageBounds.toFloat(), true, 12.0f);
        ui::drawPlate (g, startBounds.toFloat(), true, 12.0f);
        ui::drawPlate (g, plateBounds.toFloat(), true, 12.0f);
        ui::drawRecess (g, helpBounds.toFloat(), 10.0f);
    }

    void AudioSettingsComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 18);

        languageBounds = area.removeFromTop (64);
        auto row = languageBounds.reduced (24, 16);
        languageCaption.setBounds (row.removeFromLeft (180));
        languageBox.setBounds (row.removeFromLeft (180));
        row.removeFromLeft (12);
        if (restartButton.isVisible())
        {
            restartButton.setBounds (row.removeFromLeft (170));
            row.removeFromLeft (12);
        }
        languageNote.setBounds (row);
        area.removeFromTop (10);

        startBounds = area.removeFromTop (64);
        auto start = startBounds.reduced (24, 15);
        startCaption.setBounds (start.removeFromLeft (180));
        const int w = std::min (210, start.getWidth() / 4);
        startToggle.setBounds (start.removeFromLeft (w));
        for (auto* b : { &shortcutsButton, &toolsButton, &setupButton })
            b->setBounds (start.removeFromLeft (w).withTrimmedLeft (8));
        area.removeFromTop (10);

        helpBounds = area.removeFromBottom (112);
        help.setBounds (helpBounds.reduced (18, 10));
        area.removeFromBottom (14);

        plateBounds = area;
        area = area.reduced (24, 22);
        viewport.setBounds (area);

        const int width = juce::jmin (760, area.getWidth() - viewport.getScrollBarThickness());
        selector.setSize (width, juce::jmax (selector.getHeight(), 420));
    }
}
