#pragma once

#include "instruments/Instrument.h"
#include "library/LibraryIndex.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>

namespace amt::library
{
    /**
        Biblioteca de instrumentos y efectos:
        - Plugins VST3 (carpetas estándar del sistema y las del usuario).
        - Bibliotecas de muestras SFZ y SoundFont 2 (carpetas del usuario).

        Guarda el catálogo y las carpetas en la carpeta de datos del programa.
        El escaneo se hace en un hilo aparte; si un plugin cuelga o cierra el
        programa durante el escaneo, la próxima vez se salta (lista negra).
    */
    class LibraryManager final : private juce::Thread,
                                 public juce::ChangeBroadcaster
    {
    public:
        explicit LibraryManager (const juce::File& dataFolder);
        ~LibraryManager() override;

        const LibraryIndex& index() const noexcept { return catalog; }

        // --- Carpetas -----------------------------------------------------------
        juce::Array<juce::File> getFolders() const { return folders; }
        void addFolder (const juce::File& folder);
        void removeFolder (const juce::File& folder);

        /** Carpetas estándar de plugins VST3 del sistema (se escanean siempre). */
        static juce::FileSearchPath defaultPluginFolders();

        // --- Escaneo --------------------------------------------------------------
        struct ScanStatus
        {
            bool scanning = false;
            float progress = 0.0f;            // 0..1 (o -1 si es indeterminado)
            juce::String currentItem;
            juce::String lastSummary;         // resumen del último escaneo
        };

        /** Escanea muestras y, si scanPlugins es true, también plugins VST3. */
        void startScan (bool scanPlugins);
        void cancelScan();
        /**
            true si el catálogo guardado es de una versión que listaba como instrumentos las piezas internas
            de otros SFZ, y todas las carpetas están accesibles para volver a buscar sin perder nada.
        */
        bool needsRescan() const;
        /** Vuelve a leer el catálogo si otro programa (el servidor MCP) lo ha cambiado. */
        void refreshFromDisk();
        ScanStatus getScanStatus() const;

        /** Plugins que fallaron al escanear (no se vuelven a probar hasta que se borre la lista). */
        juce::StringArray getBlacklistedPlugins() const;
        void clearBlacklist();

        // --- Favoritos ------------------------------------------------------------
        void setFavourite (EntryKind kind, const std::string& location, bool favourite);

        // --- Carga de instrumentos ------------------------------------------------
        using LoadCallback = std::function<void (std::unique_ptr<instruments::Instrument>, const juce::String& error)>;

        /**
            Carga un instrumento de la biblioteca. Las muestras se leen en un hilo de
            trabajo; los plugins se crean en el hilo de interfaz. El callback se llama
            siempre en el hilo de interfaz (y no se llama si el gestor se destruye antes).
        */
        void loadInstrument (const LibraryEntry& entry, double sampleRate, int blockSize, LoadCallback callback,
                             std::function<void (instruments::Instrument&)> prepare = {});
        /** Carpeta de library.xml. */
        const juce::File& getDataFolder() const noexcept { return dataFolder; }

        using EffectLoadCallback = std::function<void (std::unique_ptr<juce::AudioPluginInstance>, const juce::String& error)>;

        /** Crea un plugin de efecto por su identificador. El callback llega en el hilo de interfaz. */
        void loadEffectPlugin (const juce::String& identifier, double sampleRate, int blockSize, EffectLoadCallback callback);

        /** Archivo .vst3 de un plugin de la lista (vacío si no está). */
        juce::String pluginFileFor (const juce::String& identifier) const;

        /** Busca una entrada por tipo y ubicación. Un plugin vale aunque aquí esté instalado en otra carpeta. */
        const LibraryEntry* find (EntryKind kind, const std::string& location) const { return catalog.findAnywhere (kind, location); }

    private:
        void run() override;
        /** En un proceso aparte o en este, según los ajustes. */
        void createPlugin (const juce::PluginDescription& description, double sampleRate, int blockSize, EffectLoadCallback done);
        void scanPluginFolders();
        std::vector<LibraryEntry> pluginEntries() const;
        void finishScan (std::vector<LibraryEntry> samples, bool includedPlugins, const juce::String& summary);

        void load();
        void save() const;

        juce::File dataFolder, libraryFile, pluginListFile, deadMansPedal;
        mutable juce::Time libraryFileTime;     // tal como lo dejó este programa

        LibraryIndex catalog;
        juce::Array<juce::File> folders;

        juce::AudioPluginFormatManager formatManager;
        juce::KnownPluginList knownPlugins;

        int catalogVersion = 0;             // versión con la que se hizo el último escaneo guardado
        std::atomic<int> innerParts { 0 };  // piezas que no se listan, según el último escaneo

        std::atomic<bool> scanPluginsRequested { false };
        mutable juce::CriticalSection statusLock;
        ScanStatus status;

        juce::ThreadPool loaderPool { juce::ThreadPoolOptions{}.withThreadName ("AMT carga").withNumberOfThreads (1) };
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryManager)
    };
}
