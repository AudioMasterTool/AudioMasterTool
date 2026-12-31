#include "library/DownloadManager.h"
#include "core/DataFolder.h"
#include "i18n/I18n.h"
#include "sfz/SfzFile.h"

#include "core/Paths.h"
#include "library/OnlineSearch.h"
#include "library/PortablePath.h"

#include <juce_cryptography/juce_cryptography.h>

#include <cstring>
#include <map>
#include <optional>

namespace amt::library
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        /** Datos del catálogo (rutas, direcciones, nombres): sin traducir. */
        juce::String raw (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }
        juce::String u (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }

        const char* const markerName = ".amt-contenido.xml";

        /**
            Contenidos que no están en el catálogo fijo (encontrados en Internet): se guardan
            en la marca de cada instalación y se conservan aquí (nunca se borran durante la
            ejecución, así los punteros que se devuelven siguen siendo válidos).
        */
        struct Registry
        {
            juce::CriticalSection lock;
            std::map<std::string, ContentItem> items;
        };

        Registry& registry()
        {
            static Registry r;
            return r;
        }

        const ContentItem* registryFind (const std::string& id)
        {
            auto& r = registry();
            const juce::ScopedLock sl (r.lock);
            const auto it = r.items.find (id);
            return it != r.items.end() ? &it->second : nullptr;
        }

        const ContentItem* registryAdd (const ContentItem& item)
        {
            auto& r = registry();
            const juce::ScopedLock sl (r.lock);
            auto& slot = r.items[item.id];
            slot = item;
            return &slot;
        }

        /** Al reinstalar una biblioteca se conservan las teclas que el usuario haya cambiado en ella. */
        void keepKeyChanges (const juce::File& oldFolder, const juce::File& newFolder)
        {
            if (! oldFolder.isDirectory())
                return;

            const auto extension = juce::String::fromUTF8 (sfzfile::changesFileFor ({}).c_str());
            for (const auto& entry : juce::RangedDirectoryIterator (oldFolder, true, "*" + extension, juce::File::findFiles))
            {
                const auto relative = entry.getFile().getRelativePathFrom (oldFolder);
                const auto target = newFolder.getChildFile (relative);
                if (target.isAChildOf (newFolder) && target.getParentDirectory().isDirectory())
                    entry.getFile().copyFileTo (target);
            }
        }

        /** Lee la marca de una carpeta instalada (contenidos encontrados en Internet). */
        /** Todas las carpetas donde puede haber contenido instalado: las de ahora y las de antes. */
        juce::Array<juce::File> installRoots()
        {
            juce::Array<juce::File> roots;
            for (const auto& r : amt::folders::allRoots())
                roots.addArray ({ r.getChildFile ("Biblioteca"), r.getChildFile ("Plugins") });
            return roots;
        }

        std::optional<ContentItem> itemFromMarker (const juce::File& folder)
        {
            auto xml = juce::XmlDocument::parse (folder.getChildFile (markerName));
            if (xml == nullptr || ! xml->hasTagName ("AMTCONTENT"))
                return std::nullopt;

            ContentItem item;
            item.id = xml->getStringAttribute ("id").toStdString();
            if (item.id.empty() || makeContentId (item.id) != item.id)
                return std::nullopt;
            item.name = xml->getStringAttribute ("name").toStdString();
            item.category = xml->getStringAttribute ("category").toStdString();
            item.description = xml->getStringAttribute ("description").toStdString();
            item.author = xml->getStringAttribute ("author").toStdString();
            item.license = xml->getStringAttribute ("license").toStdString();
            item.licenseUrl = xml->getStringAttribute ("licenseUrl").toStdString();
            item.licenseNotes = xml->getStringAttribute ("notes").toStdString();
            item.homepage = xml->getStringAttribute ("homepage").toStdString();
            item.url = xml->getStringAttribute ("url").toStdString();
            item.repository = xml->getStringAttribute ("repository").toStdString();
            item.branch = xml->getStringAttribute ("branch").toStdString();
            item.commit = xml->getStringAttribute ("commit").toStdString();
            item.fromSearch = xml->getBoolAttribute ("fromSearch", true);
            item.approxBytes = static_cast<std::uint64_t> (std::max<juce::int64> (0, xml->getStringAttribute ("bytes").getLargeIntValue()));
            item.use = static_cast<LicenseUse> (juce::jlimit (0, 3, xml->getIntAttribute ("useCode", 3)));
            item.kind = static_cast<ContentKind> (juce::jlimit (0, 3, xml->getIntAttribute ("kind", 0)));
            return item;
        }
    }

    const ContentItem* DownloadManager::findItem (const std::string& id)
    {
        if (const auto* item = findContent (id))
            return item;
        return registryFind (id);
    }

    std::vector<const ContentItem*> DownloadManager::installedFromSearch()
    {
        std::vector<const ContentItem*> result;
        auto& r = registry();
        const juce::ScopedLock sl (r.lock);
        for (const auto& [id, item] : r.items)
            if (installFolder (item).getChildFile (markerName).existsAsFile())
                result.push_back (&item);
        return result;
    }

    DownloadManager::DownloadManager (LibraryManager& lib)
        : juce::Thread ("AMT descargas"), library (lib)
    {
        // Contenidos instalados desde el buscador en sesiones anteriores
        for (const auto& root : installRoots())
            if (root.isDirectory())
                for (const auto& folder : root.findChildFiles (juce::File::findDirectories, false))
                    if (auto item = itemFromMarker (folder); item.has_value() && findContent (item->id) == nullptr
                                                             && installFolder (*item) == folder)
                        registryAdd (*item);

        startTimer (700);
    }

    DownloadManager::~DownloadManager()
    {
        stopTimer();
        cancelAll();
        stopThread (10000);
        alive.reset();
    }

    juce::File DownloadManager::contentRoot()
    {
        return portable::contentRoot();
    }

    juce::File DownloadManager::pluginRoot()
    {
        return amt::folders::root().getChildFile ("Plugins");
    }

    juce::File DownloadManager::installFolder (const ContentItem& item)
    {
        const juce::String kind (item.kind == ContentKind::pluginArchive ? "Plugins" : "Biblioteca");
        for (const auto& r : amt::folders::allRoots())
            if (const auto folder = r.getChildFile (kind).getChildFile (raw (item.id)); folder.getChildFile (markerName).existsAsFile())
                return folder;
        return amt::folders::root().getChildFile (kind).getChildFile (raw (item.id));
    }

    const ContentItem* DownloadManager::contentForFile (const juce::File& file)
    {
        for (const auto& root : installRoots())
        {
            if (! file.isAChildOf (root))
                continue;
            auto relative = file.getRelativePathFrom (root).replaceCharacter ('\\', '/');
            const auto id = relative.upToFirstOccurrenceOf ("/", false, false);
            if (const auto* item = findItem (id.toStdString()))
                return item;
            if (auto marked = itemFromMarker (root.getChildFile (id)); marked.has_value() && marked->id == id.toStdString())
                return registryAdd (*marked);
            if (const auto* item = findContentForFolder (id.toStdString()))      // carpeta con otro de sus nombres
                return item;
        }
        return nullptr;
    }

    const ContentItem* DownloadManager::contentForEntry (const LibraryEntry& entry, const LibraryManager& lib)
    {
        if (entry.kind == EntryKind::sfz || entry.kind == EntryKind::sf2)
        {
            const auto file = fileFromPath (u (entry.location));
            return file != juce::File() ? contentForFile (file) : nullptr;
        }

        const auto file = fileFromPath (lib.pluginFileFor (u (entry.location)));
        return file != juce::File() ? contentForFile (file) : nullptr;
    }

    bool DownloadManager::isInstalled (const ContentItem& item) const
    {
        return installFolder (item).getChildFile (markerName).existsAsFile();
    }

    DownloadManager::Status DownloadManager::getStatus (const std::string& id) const
    {
        {
            const juce::ScopedLock sl (lock);
            if (const auto it = statuses.find (id); it != statuses.end() && it->second.state != State::installed)
                return it->second;
        }

        Status s;
        if (const auto* item = findItem (id))
            s.state = isInstalled (*item) ? State::installed : State::notInstalled;
        return s;
    }

    bool DownloadManager::isBusy() const
    {
        const juce::ScopedLock sl (lock);
        return ! queue.empty() || ! current.empty();
    }

    void DownloadManager::setStatus (const std::string& id, State state, float progress, const juce::String& message)
    {
        {
            const juce::ScopedLock sl (lock);
            statuses[id] = { state, progress, message };
        }
        changed.store (true);
        // El hilo de interfaz se entera por el temporizador (no se llama a la interfaz desde aquí).
    }

    bool DownloadManager::cancelled (const std::string& id) const
    {
        const juce::ScopedLock sl (lock);
        return threadShouldExit() || cancelRequests.count (id) > 0;
    }

    void DownloadManager::downloadItem (const ContentItem& item)
    {
        if (findContent (item.id) != nullptr)
        {
            download (item.id);
            return;
        }
        if (! item.fromSearch || ! isValidRepositoryName (item.repository) || makeContentId (item.id) != item.id)
            return;
        registryAdd (item);
        download (item.id);
    }

    void DownloadManager::download (const std::string& id)
    {
        const auto* item = findItem (id);
        if (item == nullptr)
            return;

        {
            const juce::ScopedLock sl (lock);
            if (current == id || std::find (queue.begin(), queue.end(), id) != queue.end())
                return;
            cancelRequests.erase (id);
            queue.push_back (id);
            statuses[id] = { State::queued, 0.0f, {} };
        }

        if (! isThreadRunning())
            startThread (juce::Thread::Priority::low);
        sendChangeMessage();
    }

    int DownloadManager::downloadRecommended()
    {
        int count = 0;
        for (const auto& item : contentCatalog())
        {
            if (item.recommended && ! isInstalled (item))
            {
                download (item.id);
                ++count;
            }
        }
        return count;
    }

    void DownloadManager::cancel (const std::string& id)
    {
        {
            const juce::ScopedLock sl (lock);
            if (const auto it = std::find (queue.begin(), queue.end(), id); it != queue.end())
            {
                queue.erase (it);
                statuses.erase (id);
            }
            else if (current == id)
            {
                cancelRequests.insert (id);
            }
        }
        sendChangeMessage();
    }

    void DownloadManager::cancelAll()
    {
        const juce::ScopedLock sl (lock);
        for (const auto& id : queue)
            statuses.erase (id);
        queue.clear();
        if (! current.empty())
            cancelRequests.insert (current);
    }

    juce::String DownloadManager::uninstall (const std::string& id)
    {
        const auto* item = findItem (id);
        if (item == nullptr)
            return u ("Contenido desconocido.");

        {
            const juce::ScopedLock sl (lock);
            if (current == id)
                return u ("Se está descargando: cancélalo primero.");
        }

        const auto folder = installFolder (*item);
        library.removeFolder (folder);
        if (folder.exists() && ! folder.deleteRecursively())
            return u ("No se pudo borrar ") + folder.getFullPathName()
                 + u (". Cierra los programas que estén usando esos archivos y vuelve a intentarlo.");

        {
            const juce::ScopedLock sl (lock);
            statuses.erase (id);
        }
        rescanSamples = true;
        rescanPlugins = rescanPlugins || item->kind == ContentKind::pluginArchive;
        sendChangeMessage();
        return {};
    }

    // =====================================================================================
    void DownloadManager::run()
    {
        while (! threadShouldExit())
        {
            std::string id;
            {
                const juce::ScopedLock sl (lock);
                if (queue.empty())
                {
                    current.clear();
                    return;
                }
                id = queue.front();
                queue.pop_front();
                current = id;
            }

            const auto* found = findItem (id);
            const auto error = found != nullptr ? process (*found) : u ("Contenido desconocido.");

            bool wasCancelled = false;
            {
                const juce::ScopedLock sl (lock);
                wasCancelled = cancelRequests.erase (id) > 0;
                current.clear();
            }

            if (wasCancelled)
            {
                const juce::ScopedLock sl (lock);
                statuses.erase (id);
            }
            else if (error.isNotEmpty())
            {
                setStatus (id, State::failed, 0.0f, error);
            }
            else
            {
                setStatus (id, State::installed, 1.0f);
            }
        }
    }

    juce::String DownloadManager::process (const ContentItem& source)
    {
        auto item = source;

        // Encontrado en Internet: se fija el commit actual y se descarga exactamente ese.
        if (item.fromSearch && item.kind == ContentKind::sampleRepository && ! isCommitHash (item.commit))
        {
            setStatus (item.id, State::downloading, -1.0f, u ("Consultando GitHub..."));
            juce::String error;
            item.commit = online::resolveCommit (item.repository, item.branch, error);
            if (error.isNotEmpty())
                return error;
            item.url = codeloadZipUrl (item.repository, item.commit);
        }
        if (! isAllowedDownloadUrl (item.url))
            return u ("Dirección de descarga no válida.");

        const auto finalFolder = installFolder (item);
        const auto parent = finalFolder.getParentDirectory();
        if (! parent.createDirectory())
            return u ("No se puede crear la carpeta ") + parent.getFullPathName();

        // Espacio: el archivo descargado más lo extraído, con margen.
        const auto needed = static_cast<juce::int64> (item.approxBytes * 22 / 10) + 64ll * 1024 * 1024;
        if (parent.getBytesFreeOnVolume() < needed)
            return u ("No hay espacio suficiente. Hacen falta unos ")
                 + u (formatBytes (static_cast<std::uint64_t> (needed))) + u (" libres en ") + parent.getFullPathName();

        const auto downloads = contentRoot().getChildFile (".descargas");
        downloads.createDirectory();
        const auto downloaded = downloads.getChildFile (raw (item.id) + ".part");
        const auto adjustments = downloads.getChildFile (raw (item.id) + ".ajustes.part");
        const auto staging = parent.getChildFile (raw (item.id) + ".instalando");

        auto cleanUp = [&]
        {
            downloaded.deleteFile();
            adjustments.deleteFile();
            staging.deleteRecursively();
        };
        cleanUp();

        auto error = fetch (item, downloaded);
        if (error.isEmpty())
        {
            setStatus (item.id, State::verifying, -1.0f);
            error = verify (item, downloaded);
        }
        if (error.isEmpty() && ! item.adjustUrl.empty() && ! cancelled (item.id))
        {
            auto extra = item;              // los ajustes del proyecto, con su propia huella
            extra.url = item.adjustUrl;
            extra.sha256 = item.adjustSha256;
            extra.commit.clear();
            extra.approxBytes = 1024 * 1024;
            error = isAllowedDownloadUrl (extra.url) ? fetch (extra, adjustments) : u ("Dirección de descarga no válida.");
            if (error.isEmpty())
                error = verify (extra, adjustments);
        }
        if (error.isEmpty() && ! cancelled (item.id))
        {
            setStatus (item.id, State::installing, -1.0f);
            error = install (item, downloaded, staging);
            if (error.isEmpty() && ! item.adjustUrl.empty())
            {
                auto extra = item;
                extra.kind = ContentKind::sampleArchive;    // rutas tal cual, encima de lo instalado
                error = install (extra, adjustments, staging);
            }
        }
        if (error.isEmpty() && ! cancelled (item.id))
            error = validateInstall (item, staging);
        if (error.isEmpty() && cancelled (item.id))
            error = u ("Cancelado.");

        if (error.isEmpty())
        {
            writeLicence (item, staging);
            keepKeyChanges (finalFolder, staging);
            if (finalFolder.exists() && ! finalFolder.deleteRecursively())
                error = u ("No se puede sustituir la instalación anterior en ") + finalFolder.getFullPathName();
            else if (! staging.moveFileTo (finalFolder))
                error = u ("No se pudo terminar la instalación en ") + finalFolder.getFullPathName();
        }

        cleanUp();

        if (error.isEmpty())
        {
            const bool plugin = item.kind == ContentKind::pluginArchive;
            std::weak_ptr<bool> weak = alive;
            juce::MessageManager::callAsync ([this, weak, finalFolder, plugin]
            {
                if (weak.lock() == nullptr)
                    return;   // el gestor ya no existe (se cerró el programa)
                foldersToAdd.push_back (finalFolder);
                rescanSamples = true;
                rescanPlugins = rescanPlugins || plugin;
            });
        }
        return error;
    }

    juce::String DownloadManager::fetch (const ContentItem& item, const juce::File& target)
    {
        setStatus (item.id, State::downloading, 0.0f);

        int statusCode = 0;
        juce::StringPairArray headers;
        const auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                 .withConnectionTimeoutMs (20000)
                                 .withNumRedirectsToFollow (10)
                                 .withStatusCode (&statusCode)
                                 .withResponseHeaders (&headers);

        auto stream = juce::URL (raw (item.url)).createInputStream (options);
        if (stream == nullptr)
            return u ("No se pudo conectar. Comprueba la conexión a Internet.");
        if (statusCode != 200)
            return u ("El servidor respondió con el código ") + juce::String (statusCode) + ".";

        juce::FileOutputStream out (target);
        if (! out.openedOk())
            return u ("No se puede escribir en ") + target.getFullPathName();
        out.setPosition (0);
        out.truncate();

        const auto reported = stream->getTotalLength();
        const auto expected = reported > 0 ? reported : static_cast<juce::int64> (item.approxBytes);
        // Protección contra respuestas anómalas (el tamaño de los repositorios de GitHub es aproximado)
        const auto limit = static_cast<juce::int64> (item.approxBytes) * (item.fromSearch ? 5 : 3) + 256ll * 1024 * 1024;

        juce::HeapBlock<char> buffer (256 * 1024);
        juce::int64 total = 0;

        while (! stream->isExhausted())
        {
            if (cancelled (item.id))
                return u ("Cancelado.");

            const int read = stream->read (buffer.get(), 256 * 1024);
            if (read < 0)
                return u ("Error de red durante la descarga.");
            if (read == 0)
            {
                if (stream->isExhausted())
                    break;
                continue;
            }

            if (! out.write (buffer.get(), static_cast<size_t> (read)))
                return u ("Error al escribir la descarga (¿disco lleno?).");

            total += read;
            if (total > limit)
                return u ("La descarga es mucho mayor de lo esperado; se ha detenido por seguridad.");

            setStatus (item.id, State::downloading, juce::jlimit (0.0f, 1.0f, static_cast<float> (total) / static_cast<float> (expected)));
        }

        out.flush();
        if (out.getStatus().failed())
            return u ("Error al escribir la descarga: ") + out.getStatus().getErrorMessage();
        if (reported > 0 && total != reported)
            return u ("La descarga se cortó antes de terminar. Vuelve a intentarlo.");
        if (total == 0)
            return u ("La descarga está vacía.");
        return {};
    }

    juce::String DownloadManager::verify (const ContentItem& item, const juce::File& downloaded)
    {
        if (! item.sha256.empty())
        {
            juce::FileInputStream in (downloaded);
            if (! in.openedOk())
                return u ("No se puede leer la descarga.");
            const auto hash = juce::SHA256 (in).toHexString();
            if (! hash.equalsIgnoreCase (u (item.sha256)))
                return u ("La descarga no coincide con la versión verificada (huella SHA-256 distinta). No se ha instalado nada.");
            return {};
        }

        if (! item.commit.empty())
        {
            juce::FileInputStream in (downloaded);
            if (! in.openedOk())
                return u ("No se puede leer la descarga.");

            const auto size = in.getTotalLength();
            const auto tailSize = static_cast<int> (std::min<juce::int64> (size, 65557));
            juce::HeapBlock<std::uint8_t> tail (static_cast<size_t> (tailSize));
            in.setPosition (size - tailSize);
            if (in.read (tail.get(), tailSize) != tailSize)
                return u ("No se puede leer la descarga.");

            const auto comment = zipCommentFromTail (tail.get(), static_cast<std::size_t> (tailSize));
            if (! comment.has_value() || *comment != item.commit)
                return u ("La descarga no corresponde a la versión verificada del repositorio. No se ha instalado nada.");
            return {};
        }

        return u ("El catálogo no tiene datos para verificar esta descarga.");
    }

    juce::String DownloadManager::install (const ContentItem& item, const juce::File& downloaded, const juce::File& staging)
    {
        if (! staging.createDirectory())
            return u ("No se puede crear ") + staging.getFullPathName();

        if (item.kind == ContentKind::soundFontFile)
        {
            const auto name = juce::File::createLegalFileName (raw (item.fileName));
            return downloaded.copyFileTo (staging.getChildFile (name)) ? juce::String()
                                                                       : u ("No se pudo copiar el archivo descargado.");
        }

        juce::ZipFile zip (downloaded);
        if (zip.getNumEntries() == 0)
            return u ("El archivo descargado no es un zip válido.");

        int extracted = 0;
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            if (cancelled (item.id))
                return u ("Cancelado.");

            const auto* entry = zip.getEntry (i);
            const auto relative = archiveTargetPath (item, entry->filename.toStdString());
            if (relative.empty())
                continue;

            const auto target = staging.getChildFile (raw (relative));
            if (! target.isAChildOf (staging))
                continue;   // nunca fuera de la carpeta de instalación

            if (entry->filename.endsWithChar ('/') || entry->filename.endsWithChar ('\\'))
            {
                target.createDirectory();
                continue;
            }

            if (! target.getParentDirectory().createDirectory())
                return u ("No se puede crear ") + target.getParentDirectory().getFullPathName();

            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
            if (in == nullptr)
                return u ("No se puede leer ") + entry->filename + u (" dentro del zip.");

            juce::FileOutputStream out (target);
            if (! out.openedOk())
                return u ("No se puede escribir ") + target.getFullPathName();
            out.setPosition (0);
            out.truncate();
            if (out.writeFromInputStream (*in, -1) < 0 || (out.flush(), out.getStatus().failed()))
                return u ("Error al extraer ") + entry->filename + u (" (¿disco lleno?).");

            ++extracted;
            setStatus (item.id, State::installing, static_cast<float> (i + 1) / static_cast<float> (zip.getNumEntries()));
        }

        if (extracted == 0)
            return u ("El zip no contiene lo esperado. No se ha instalado nada.");
        return {};
    }

    juce::String DownloadManager::validateInstall (const ContentItem& item, const juce::File& folder)
    {
        int sfz = 0, sf2 = 0, vst3 = 0, lfsPointers = 0;
        for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFilesAndDirectories))
        {
            const auto f = entry.getFile();
            const auto ext = f.getFileExtension().toLowerCase();
            if (entry.isDirectory())
            {
                if (ext == ".vst3")
                    ++vst3;
                continue;
            }

            // Archivo puntero de Git LFS en lugar del contenido real
            if (entry.getFileSize() < 1024 && (ext == ".wav" || ext == ".flac" || ext == ".ogg" || ext == ".sf2" || ext == ".sfz"))
            {
                if (f.loadFileAsString().startsWith ("version https://git-lfs"))
                {
                    ++lfsPointers;
                    continue;
                }
            }

            if (ext == ".sfz")
                ++sfz;
            else if (ext == ".sf2")
            {
                juce::FileInputStream in (f);
                char header[12] {};
                if (in.openedOk() && in.read (header, 12) == 12 && std::memcmp (header, "RIFF", 4) == 0 && std::memcmp (header + 8, "sfbk", 4) == 0)
                    ++sf2;
            }
            else if (ext == ".vst3")
                ++vst3;
        }

        if (lfsPointers > 0)
            return u ("Este repositorio guarda sus muestras con Git LFS y GitHub no las incluye en la descarga. "
                      "Descárgalo desde su página y añade la carpeta en Instrumentos.");
        if (item.kind == ContentKind::pluginArchive)
            return vst3 > 0 ? juce::String() : u ("El archivo no contiene ningún plugin VST3.");
        if (sfz + sf2 == 0)
            return u ("No contiene instrumentos SFZ ni SoundFont utilizables. No se ha instalado nada.");
        return {};
    }

    void DownloadManager::writeLicence (const ContentItem& item, const juce::File& folder)
    {
        juce::String text;
        text << raw (item.name) << "\n"
             << u ("Autor: ") << raw (item.author) << "\n"
             << u ("Licencia: ") << raw (item.license) << "  (" << raw (item.licenseUrl) << ")\n"
             << u ("Uso: ") << u (licenseUseLabel (item.use)) << u (". ") << u (licenseUseExplanation (item.use)) << "\n";
        if (! item.licenseNotes.empty())
            text << u ("Condiciones: ") << raw (item.licenseNotes) << "\n";
        if (item.use == LicenseUse::attribution || item.use == LicenseUse::conditions)
            text << u ("Atribución: ") << u (attributionText (item)) << "\n";
        text << u ("Origen: ") << raw (item.homepage) << "\n"
             << u ("Descargado de: ") << raw (item.url) << "\n"
             << u ("Esto es una guía; el texto completo de la licencia es el que vale.") << "\n";
        folder.getChildFile ("LICENCIA.txt").replaceWithText (text, false, false, "\r\n");

        juce::XmlElement marker ("AMTCONTENT");
        marker.setAttribute ("id", raw (item.id));
        marker.setAttribute ("name", raw (item.name));
        marker.setAttribute ("license", raw (item.license));
        marker.setAttribute ("use", u (licenseUseLabel (item.use)));
        marker.setAttribute ("url", raw (item.url));
        marker.setAttribute ("installed", juce::Time::getCurrentTime().toISO8601 (true));
        marker.setAttribute ("useCode", static_cast<int> (item.use));
        marker.setAttribute ("kind", static_cast<int> (item.kind));
        marker.setAttribute ("category", raw (item.category));
        marker.setAttribute ("description", raw (item.description));
        marker.setAttribute ("author", raw (item.author));
        marker.setAttribute ("licenseUrl", raw (item.licenseUrl));
        marker.setAttribute ("notes", raw (item.licenseNotes));
        marker.setAttribute ("homepage", raw (item.homepage));
        marker.setAttribute ("repository", raw (item.repository));
        marker.setAttribute ("branch", raw (item.branch));
        marker.setAttribute ("commit", raw (item.commit));
        marker.setAttribute ("fromSearch", item.fromSearch);
        marker.setAttribute ("bytes", juce::String (static_cast<juce::int64> (item.approxBytes)));
        marker.writeTo (folder.getChildFile (markerName));
    }

    void DownloadManager::timerCallback()
    {
        for (const auto& folder : foldersToAdd)
            library.addFolder (folder);
        foldersToAdd.clear();

        if ((rescanSamples || rescanPlugins) && ! library.getScanStatus().scanning && ! isBusy())
        {
            library.startScan (rescanPlugins);
            rescanSamples = rescanPlugins = false;
        }

        if (changed.exchange (false))
            sendChangeMessage();   // la interfaz refresca el progreso
    }
}
