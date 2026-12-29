#pragma once

#include "plugins/Vst3Preset.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

namespace amt::plugins
{
    /** Ajuste: los plugins, en un proceso aparte (de serie, sí). */
    constexpr const char* separateProcessSetting = "plugins.separateProcess";

    /**
        Un plugin que funciona en otro proceso y se usa como si estuviera en este. Si se cierra o se cuelga, el programa
        sigue: el sonido pasa sin él, se avisa y se vuelve a abrir con sus últimos ajustes.
    */
    class RemotePlugin : public juce::AudioPluginInstance,
                         public Vst3Class
    {
    public:
        using juce::AudioPluginInstance::BusesProperties;
        using Created = std::function<void (std::unique_ptr<juce::AudioPluginInstance>, const juce::String& error)>;

        /**
            Lo abre (hilo de mensajes; 'done' se llama después, en el mismo hilo). 'executable': el programa que hace de
            proceso del plugin; vacío, este mismo.
        */
        static void create (const juce::PluginDescription& description, double sampleRate, int blockSize, Created done, const juce::File& executable = {});

        /** Este hilo es el de la tarjeta de sonido: a un plugin lento no se le espera. En los demás (exportar), sí. */
        static void markAudioThread() noexcept;

        virtual bool isAlive() const noexcept = 0;
        /** Veces que se ha vuelto a abrir. */
        virtual int getRestarts() const noexcept = 0;

        /** Qué ha pasado con un plugin, para decírselo al usuario (hilo de mensajes). */
        static void setTroubleHandler (std::function<void (const juce::String& plugin, const juce::String& what)> handler);

        /** Si los plugins se abren así (lo elige el usuario en Ajustes; de serie, sí). */
        static bool isWanted() noexcept;
        static void setWanted (bool shouldBeSeparate) noexcept;

    protected:
        using juce::AudioPluginInstance::AudioPluginInstance;
    };

    /** Busca plugins en otro proceso: si uno se cierra al examinarlo, se aparta y se sigue con los demás. */
    std::unique_ptr<juce::KnownPluginList::CustomScanner> createRemoteScanner (const juce::File& executable = {});
}
