#pragma once

#include "core/AudioEngine.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace amt::modules
{
    /**
        Ajustes: idioma de la interfaz (se aplica al reiniciar), tamaño de la interfaz y de la letra, y selección de controlador,
        dispositivo, canales, frecuencia y búfer.
    */
    class AudioSettingsComponent final : public juce::Component,
                                         private juce::ChangeListener
    {
    public:
        AudioSettingsComponent (AudioEngine& engine, juce::PropertiesFile& settings);
        ~AudioSettingsComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void visibilityChanged() override;

    private:
        void languageChanged();
        /** Listas y aviso de los tamaños (se cambian también con el teclado). */
        void refreshSizes();
        void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshSizes(); }

        juce::PropertiesFile& settings;
        juce::Label languageCaption, languageNote;
        juce::ComboBox languageBox;
        juce::TextButton restartButton;
        juce::Label sizeCaption, interfaceLabel, textLabel, sizeNote;
        juce::ComboBox interfaceBox, textBox;
        juce::Label startCaption;
        juce::ToggleButton startToggle, pluginsToggle;
        juce::Label pluginsCaption, pluginsNote;
        juce::TextButton shortcutsButton, toolsButton, setupButton;
        juce::Label folderCaption, folderPath;
        juce::TextButton folderChange, folderOpen, folderDefault;
        void refreshFolder();
        juce::Label help;
        juce::Rectangle<int> languageBounds, sizeBounds, startBounds, pluginsBounds, folderBounds, plateBounds, helpBounds;
        juce::AudioDeviceSelectorComponent selector;
        juce::Viewport viewport;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioSettingsComponent)
    };
}
