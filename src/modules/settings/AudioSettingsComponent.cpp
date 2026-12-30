#include "modules/settings/AudioSettingsComponent.h"

#include "app/DataFolderChooser.h"
#include "app/Shell.h"
#include "app/StartComponent.h"
#include "core/DataFolder.h"
#include "core/Restart.h"
#include "keys/ShortcutsPanel.h"
#include "plugins/RemotePlugin.h"
#include "i18n/LanguageSetup.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Scaling.h"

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

        ui::styleCaption (sizeCaption, "Tamaño");
        interfaceLabel.setText (ui::utf8 ("Interfaz"), juce::dontSendNotification);
        textLabel.setText (juce::String::fromUTF8 (i18n::trc ("ajustes", "Letra")), juce::dontSendNotification);
        for (auto* l : { &interfaceLabel, &textLabel })
        {
            l->setFont (ui::makeFont (15.0f));
            l->setJustificationType (juce::Justification::centredRight);
        }
        interfaceBox.setTitle (ui::utf8 ("Tamaño de la interfaz"));
        interfaceBox.setTooltip (ui::utf8 ("Agranda todo a la vez: letra, botones y ondas. Es lo mejor en pantallas grandes o panorámicas"));
        interfaceBox.onChange = [this]
        {
            // Rehace la ventana: mejor cuando la lista ya se ha cerrado
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<AudioSettingsComponent> (this), size = interfaceBox.getSelectedId()]
            {
                if (safe != nullptr && size > 0)
                    ui::scaling::setInterfaceSize (size, safe->settings);
            });
        };
        textBox.setTitle (ui::utf8 ("Tamaño de la letra"));
        textBox.setTooltip (ui::utf8 ("Agranda solo el texto. Los paneles no crecen: con la letra muy grande, algún texto largo se corta"));
        textBox.onChange = [this]
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<AudioSettingsComponent> (this), size = textBox.getSelectedId()]
            {
                if (safe != nullptr && size > 0)
                    ui::scaling::setTextSize (size, safe->settings);
            });
        };
        sizeNote.setFont (ui::makeFont (13.5f));
        sizeNote.setColour (juce::Label::textColourId, ui::Colours::textDim);
        for (auto* c : std::initializer_list<juce::Component*> { &sizeCaption, &interfaceLabel, &interfaceBox, &textLabel, &textBox, &sizeNote })
            addAndMakeVisible (*c);
        refreshSizes();
        ui::scaling::changes().addChangeListener (this);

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

        ui::styleCaption (pluginsCaption, "Plugins VST3");
        pluginsToggle.setButtonText (ui::utf8 ("En un proceso aparte"));
        pluginsToggle.setTooltip (ui::utf8 ("Si un plugin falla, el programa sigue abierto y el plugin se vuelve a abrir. Quítalo solo si alguno te da problemas así"));
        pluginsToggle.setToggleState (plugins::RemotePlugin::isWanted(), juce::dontSendNotification);
        pluginsToggle.onClick = [this]
        {
            plugins::RemotePlugin::setWanted (pluginsToggle.getToggleState());
            settings.setValue (plugins::separateProcessSetting, pluginsToggle.getToggleState());
        };
        pluginsNote.setText (ui::utf8 ("Vale para los que abras a partir de ahora."), juce::dontSendNotification);
        pluginsNote.setFont (ui::makeFont (13.5f));
        pluginsNote.setColour (juce::Label::textColourId, ui::Colours::textDim);
        for (auto* c : std::initializer_list<juce::Component*> { &pluginsCaption, &pluginsToggle, &pluginsNote })
            addAndMakeVisible (*c);

        ui::styleCaption (folderCaption, "Carpeta de datos");
        folderPath.setFont (ui::makeFont (14.5f));
        folderPath.setMinimumHorizontalScale (0.6f);
        folderChange.setButtonText (ui::utf8 ("Cambiar..."));
        folderChange.setTooltip (ui::utf8 ("Dónde se guardan los instrumentos que descargas, las canciones, las exportaciones, los modelos de IA y las voces"));
        folderChange.onClick = [this]
        {
            app::chooseDataFolder (this, [safe = juce::Component::SafePointer<AudioSettingsComponent> (this)] { if (safe != nullptr) safe->refreshFolder(); });
        };
        folderOpen.setButtonText (ui::utf8 ("Abrir"));
        folderOpen.setTooltip (ui::utf8 ("Ver la carpeta en el explorador de archivos"));
        folderOpen.onClick = []
        {
            const auto folder = folders::root();
            folder.createDirectory();
            folder.revealToUser();
        };
        folderDefault.setButtonText (ui::utf8 ("La de siempre"));
        folderDefault.setTooltip (ui::utf8 ("Volver a guardar en Documentos"));
        folderDefault.onClick = [this]
        {
            app::restoreDataFolder (this, [safe = juce::Component::SafePointer<AudioSettingsComponent> (this)] { if (safe != nullptr) safe->refreshFolder(); });
        };
        for (auto* c : std::initializer_list<juce::Component*> { &folderCaption, &folderPath, &folderChange, &folderOpen })
            addAndMakeVisible (*c);
        addChildComponent (folderDefault);
        refreshFolder();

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

    AudioSettingsComponent::~AudioSettingsComponent()
    {
        ui::scaling::changes().removeChangeListener (this);
    }

    void AudioSettingsComponent::refreshFolder()
    {
        const auto path = folders::root().getFullPathName();
        folderPath.setText (path, juce::dontSendNotification);
        folderPath.setTooltip (path);
        folderDefault.setVisible (folders::isCustom());
        resized();
    }

    void AudioSettingsComponent::refreshSizes()
    {
        namespace scaling = ui::scaling;
        const auto percent = [] (int size) { return juce::String (size) + (size == 100 ? ui::utf8 (" % (normal)") : juce::String (" %")); };
        const int largest = scaling::largestInterfaceSize();
        interfaceBox.clear (juce::dontSendNotification);
        for (const int size : scaling::interfaceSizes())
        {
            interfaceBox.addItem (percent (size), size);
            interfaceBox.setItemEnabled (size, size <= largest);
        }
        interfaceBox.setSelectedId (scaling::interfaceSize(), juce::dontSendNotification);
        textBox.clear (juce::dontSendNotification);
        for (const int size : scaling::textSizes())
            textBox.addItem (percent (size), size);
        textBox.setSelectedId (scaling::textSize(), juce::dontSendNotification);
        sizeNote.setText (largest < scaling::interfaceSizes().back() ? ui::utf8 ("Interfaz, aquí: hasta ") + juce::String (largest) + " %"
                                                                     : ui::utf8 ("Se aplica al momento."),
                          juce::dontSendNotification);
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
        refreshFolder();    // se cambia también en Biblioteca
        refreshSizes();     // la ventana puede estar ahora en otra pantalla
        // Se cambia también desde la propia pantalla de arranque
        startToggle.setToggleState (app::showStartScreen (settings), juce::dontSendNotification);
    }

    void AudioSettingsComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, languageBounds.toFloat(), true, 12.0f);
        ui::drawPlate (g, sizeBounds.toFloat(), true, 12.0f);
        ui::drawPlate (g, startBounds.toFloat(), true, 12.0f);
        ui::drawPlate (g, pluginsBounds.toFloat(), true, 12.0f);
        ui::drawPlate (g, folderBounds.toFloat(), true, 12.0f);
        ui::drawPlate (g, plateBounds.toFloat(), true, 12.0f);
        if (! helpBounds.isEmpty())
            ui::drawRecess (g, helpBounds.toFloat(), 10.0f);
    }

    void AudioSettingsComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 18);

        languageBounds = area.removeFromTop (58);
        auto row = languageBounds.reduced (24, 13);
        languageCaption.setBounds (row.removeFromLeft (180));
        languageBox.setBounds (row.removeFromLeft (180));
        row.removeFromLeft (12);
        if (restartButton.isVisible())
        {
            restartButton.setBounds (row.removeFromLeft (170));
            row.removeFromLeft (12);
        }
        languageNote.setBounds (row);
        area.removeFromTop (8);

        sizeBounds = area.removeFromTop (58);
        auto sizes = sizeBounds.reduced (24, 13);
        sizeCaption.setBounds (sizes.removeFromLeft (180));
        const int labelWidth = juce::roundToInt (66.0f * ui::scaling::textFactor());
        interfaceLabel.setBounds (sizes.removeFromLeft (labelWidth));
        interfaceBox.setBounds (sizes.removeFromLeft (150).withTrimmedLeft (4));
        textLabel.setBounds (sizes.removeFromLeft (labelWidth));
        textBox.setBounds (sizes.removeFromLeft (150).withTrimmedLeft (4));
        sizes.removeFromLeft (12);
        sizeNote.setBounds (sizes);
        area.removeFromTop (8);

        startBounds = area.removeFromTop (58);
        auto start = startBounds.reduced (24, 12);
        startCaption.setBounds (start.removeFromLeft (180));
        const int w = std::min (210, start.getWidth() / 4);
        startToggle.setBounds (start.removeFromLeft (w));
        for (auto* b : { &shortcutsButton, &toolsButton, &setupButton })
            b->setBounds (start.removeFromLeft (w).withTrimmedLeft (8));
        area.removeFromTop (8);

        pluginsBounds = area.removeFromTop (58);
        auto pluginRow = pluginsBounds.reduced (24, 12);
        pluginsCaption.setBounds (pluginRow.removeFromLeft (180));
        pluginsToggle.setBounds (pluginRow.removeFromLeft (std::min (260, pluginRow.getWidth() / 3)));
        pluginRow.removeFromLeft (12);
        pluginsNote.setBounds (pluginRow);
        area.removeFromTop (8);

        folderBounds = area.removeFromTop (58);
        auto folderRow = folderBounds.reduced (24, 13);
        folderCaption.setBounds (folderRow.removeFromLeft (180));
        const int buttonWidth = std::min (130, folderRow.getWidth() / 6);
        for (auto* b : { &folderDefault, &folderOpen, &folderChange })
            if (b->isVisible() || b != &folderDefault)
                b->setBounds (folderRow.removeFromRight (buttonWidth).withTrimmedLeft (8));
        folderPath.setBounds (folderRow);
        area.removeFromTop (10);

        // En una ventana baja, el sitio es para el dispositivo de audio: los consejos están también en Ayuda
        const int helpHeight = juce::roundToInt (112.0f * std::max (1.0f, ui::scaling::textFactor()));
        help.setVisible (area.getHeight() >= helpHeight + 14 + 230);
        helpBounds = {};
        if (help.isVisible())
        {
            helpBounds = area.removeFromBottom (helpHeight);
            help.setBounds (helpBounds.reduced (18, 10));
            area.removeFromBottom (14);
        }

        plateBounds = area;
        area = area.reduced (24, 22);
        viewport.setBounds (area);

        const int width = juce::jmin (760, area.getWidth() - viewport.getScrollBarThickness());
        selector.setSize (width, juce::jmax (selector.getHeight(), 420));
    }
}
