#pragma once

#include "library/ContentCatalog.h"
#include "library/LibraryManager.h"

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <set>

namespace amt::library
{
    /**
        Descarga e instala el contenido del catálogo:
        - Comprueba el espacio libre antes de empezar.
        - Verifica cada descarga (huella SHA-256, o el commit que GitHub guarda
          en el comentario del zip) antes de instalar nada.
        - Pone encima los ajustes del proyecto, si el contenido los tiene.
        - Extrae en una carpeta temporal y solo al terminar bien la renombra,
          así una cancelación o un fallo nunca deja una instalación a medias.
        - Guarda la licencia junto al contenido y añade la carpeta a la biblioteca.
        Las descargas se hacen de una en una en un hilo aparte.
    */
    class DownloadManager final : private juce::Thread,
                                  private juce::Timer,
                                  public juce::ChangeBroadcaster
    {
    public:
        explicit DownloadManager (LibraryManager& library);
        ~DownloadManager() override;

        enum class State { notInstalled, queued, downloading, verifying, installing, installed, failed };

        struct Status
        {
            State state = State::notInstalled;
            float progress = 0.0f;          // 0..1, o -1 si no se conoce
            juce::String message;           // error o detalle
        };

        Status getStatus (const std::string& id) const;
        bool isInstalled (const ContentItem& item) const;

        void download (const std::string& id);
        /** Descarga un contenido encontrado en el buscador de Internet. */
        void downloadItem (const ContentItem& item);

        /** Contenido del catálogo o encontrado en Internet (nullptr si no se conoce). */
        static const ContentItem* findItem (const std::string& id);
        /** Contenidos instalados desde el buscador de Internet. */
        static std::vector<const ContentItem*> installedFromSearch();
        /** Pone en cola todo el pack recomendado que no esté instalado. Devuelve cuántos. */
        int downloadRecommended();
        void cancel (const std::string& id);
        void cancelAll();
        juce::String uninstall (const std::string& id);

        bool isBusy() const;

        static juce::File contentRoot();     // «Biblioteca» de la carpeta de datos (core/DataFolder.h)
        static juce::File pluginRoot();      // «Plugins» de la carpeta de datos
        /** Donde está instalado (también en una carpeta de datos anterior) o, si no lo está, donde se instalará. */
        static juce::File installFolder (const ContentItem& item);

        /** Contenido del catálogo al que pertenece un archivo instalado (nullptr si es del usuario). */
        static const ContentItem* contentForFile (const juce::File& file);

        /** Contenido del catálogo de una entrada de la biblioteca (nullptr si lo añadió el usuario). */
        static const ContentItem* contentForEntry (const LibraryEntry& entry, const LibraryManager& library);

    private:
        void run() override;
        void timerCallback() override;
        juce::String process (const ContentItem& item);
        juce::String fetch (const ContentItem& item, const juce::File& target);
        juce::String verify (const ContentItem& item, const juce::File& downloaded);
        juce::String install (const ContentItem& item, const juce::File& downloaded, const juce::File& staging);
        juce::String validateInstall (const ContentItem& item, const juce::File& folder);
        void writeLicence (const ContentItem& item, const juce::File& folder);
        void setStatus (const std::string& id, State state, float progress, const juce::String& message = {});
        bool cancelled (const std::string& id) const;

        LibraryManager& library;

        mutable juce::CriticalSection lock;
        std::deque<std::string> queue;
        std::map<std::string, Status> statuses;
        std::string current;
        std::set<std::string> cancelRequests;

        // Hilo de interfaz: reescaneos pendientes tras instalar
        bool rescanSamples = false, rescanPlugins = false;
        std::vector<juce::File> foldersToAdd;
        std::atomic<bool> changed { false };
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DownloadManager)
    };
}
