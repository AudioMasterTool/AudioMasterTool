#include "library/LibraryManager.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "sfz/SfzFile.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace amt::library
{
    namespace
    {
        constexpr int maxSampleFiles = 50000;

        // 2: las piezas internas de los SFZ no se listan.
        constexpr int currentCatalogVersion = 2;

        juce::String kindKey (EntryKind kind)
        {
            switch (kind)
            {
                case EntryKind::pluginInstrument: return "vst3i";
                case EntryKind::pluginEffect:     return "vst3fx";
                case EntryKind::sfz:              return "sfz";
                case EntryKind::sf2:              return "sf2";
            }
            return {};
        }

        std::optional<EntryKind> kindFromKey (const juce::String& key)
        {
            if (key == "vst3i")  return EntryKind::pluginInstrument;
            if (key == "vst3fx") return EntryKind::pluginEffect;
            if (key == "sfz")    return EntryKind::sfz;
            if (key == "sf2")    return EntryKind::sf2;
            return std::nullopt;
        }

        std::string toStd (const juce::String& s) { return s.toStdString(); }
        juce::String fromStd (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
    }

    LibraryManager::LibraryManager (const juce::File& folder)
        : juce::Thread ("AMT escaneo de biblioteca"),
          dataFolder (folder),
          libraryFile (folder.getChildFile ("library.xml")),
          pluginListFile (folder.getChildFile ("plugins.xml")),
          deadMansPedal (folder.getChildFile ("plugin-scan-in-progress.txt"))
    {
        dataFolder.createDirectory();
        formatManager.addFormat (std::make_unique<juce::VST3PluginFormat>());
        load();
    }

    LibraryManager::~LibraryManager()
    {
        alive.reset();   // los avisos pendientes ya no llegarán
        signalThreadShouldExit();
        stopThread (30000);
        loaderPool.removeAllJobs (true, 30000);
    }

    juce::FileSearchPath LibraryManager::defaultPluginFolders()
    {
        return juce::VST3PluginFormat().getDefaultLocationsToSearch();
    }

    // -------------------------------------------------------------------------
    // Persistencia
    // -------------------------------------------------------------------------
    void LibraryManager::load()
    {
        if (auto xml = juce::XmlDocument::parse (pluginListFile))
            knownPlugins.recreateFromXml (*xml);

        std::vector<LibraryEntry> samples;
        std::set<std::pair<int, std::string>> favourites;

        if (auto xml = juce::XmlDocument::parse (libraryFile); xml != nullptr && xml->hasTagName ("AMTLIBRARY"))
        {
            catalogVersion = xml->getIntAttribute ("version", 1);

            if (auto* f = xml->getChildByName ("FOLDERS"))
                for (auto* e : f->getChildWithTagNameIterator ("FOLDER"))
                    if (const auto folder = fileFromPath (e->getStringAttribute ("path")); folder != juce::File())
                        folders.addIfNotAlreadyThere (folder);

            if (auto* s = xml->getChildByName ("SAMPLES"))
                for (auto* e : s->getChildWithTagNameIterator ("ENTRY"))
                    if (const auto kind = kindFromKey (e->getStringAttribute ("kind")))
                        samples.push_back ({ *kind, toStd (e->getStringAttribute ("name")), toStd (e->getStringAttribute ("location")),
                                             toStd (e->getStringAttribute ("vendor")), {}, false });

            if (auto* f = xml->getChildByName ("FAVOURITES"))
                for (auto* e : f->getChildWithTagNameIterator ("FAV"))
                    if (const auto kind = kindFromKey (e->getStringAttribute ("kind")))
                        favourites.insert ({ static_cast<int> (*kind), toStd (e->getStringAttribute ("location")) });
        }

        catalog.replaceKinds ({ EntryKind::sfz, EntryKind::sf2 }, std::move (samples));
        catalog.replaceKinds ({ EntryKind::pluginInstrument, EntryKind::pluginEffect }, pluginEntries());

        for (const auto& [kind, location] : favourites)
            catalog.setFavourite (static_cast<EntryKind> (kind), location, true);
    }

    void LibraryManager::save() const
    {
        juce::XmlElement root ("AMTLIBRARY");
        root.setAttribute ("version", catalogVersion);

        auto* f = root.createNewChildElement ("FOLDERS");
        for (const auto& folder : folders)
            f->createNewChildElement ("FOLDER")->setAttribute ("path", folder.getFullPathName());

        auto* s = root.createNewChildElement ("SAMPLES");
        auto* favs = root.createNewChildElement ("FAVOURITES");

        for (const auto& e : catalog.entries())
        {
            if (e.kind == EntryKind::sfz || e.kind == EntryKind::sf2)
            {
                auto* x = s->createNewChildElement ("ENTRY");
                x->setAttribute ("kind", kindKey (e.kind));
                x->setAttribute ("name", fromStd (e.name));
                x->setAttribute ("location", fromStd (e.location));
                x->setAttribute ("vendor", fromStd (e.vendor));
            }

            if (e.favourite)
            {
                auto* x = favs->createNewChildElement ("FAV");
                x->setAttribute ("kind", kindKey (e.kind));
                x->setAttribute ("location", fromStd (e.location));
            }
        }

        dataFolder.createDirectory();
        root.writeTo (libraryFile);

        if (auto plugins = knownPlugins.createXml())
            plugins->writeTo (pluginListFile);
    }

    std::vector<LibraryEntry> LibraryManager::pluginEntries() const
    {
        std::vector<LibraryEntry> result;
        for (const auto& desc : knownPlugins.getTypes())
        {
            LibraryEntry e;
            e.kind = desc.isInstrument ? EntryKind::pluginInstrument : EntryKind::pluginEffect;
            e.name = toStd (desc.name);
            e.location = toStd (desc.createIdentifierString());
            e.vendor = toStd (desc.manufacturerName);
            e.category = toStd (desc.category);
            result.push_back (std::move (e));
        }
        return result;
    }

    // -------------------------------------------------------------------------
    // Carpetas y favoritos
    // -------------------------------------------------------------------------
    void LibraryManager::addFolder (const juce::File& folder)
    {
        if (folder.isDirectory() && ! folders.contains (folder))
        {
            folders.add (folder);
            save();
            sendChangeMessage();
        }
    }

    void LibraryManager::removeFolder (const juce::File& folder)
    {
        if (folders.contains (folder))
        {
            folders.removeAllInstancesOf (folder);
            save();
            sendChangeMessage();
        }
    }

    void LibraryManager::setFavourite (EntryKind kind, const std::string& location, bool favourite)
    {
        if (catalog.setFavourite (kind, location, favourite))
        {
            save();
            sendChangeMessage();
        }
    }

    juce::StringArray LibraryManager::getBlacklistedPlugins() const
    {
        return knownPlugins.getBlacklistedFiles();
    }

    void LibraryManager::clearBlacklist()
    {
        knownPlugins.clearBlacklistedFiles();
        save();
        sendChangeMessage();
    }

    // -------------------------------------------------------------------------
    // Escaneo
    // -------------------------------------------------------------------------
    void LibraryManager::startScan (bool scanPlugins)
    {
        if (isThreadRunning())
            return;

        {
            const juce::ScopedLock sl (statusLock);
            status.scanning = true;
            status.progress = -1.0f;
            status.currentItem.clear();
        }

        scanPluginsRequested.store (scanPlugins);
        startThread (juce::Thread::Priority::low);
        sendChangeMessage();
    }

    bool LibraryManager::needsRescan() const
    {
        if (catalogVersion >= currentCatalogVersion || catalog.count (EntryKind::sfz) == 0)
            return false;

        // Con un disco externo sin conectar, volver a buscar vaciaría parte de la lista.
        for (const auto& folder : folders)
            if (! folder.isDirectory())
                return false;
        return true;
    }

    void LibraryManager::cancelScan()
    {
        signalThreadShouldExit();
    }

    LibraryManager::ScanStatus LibraryManager::getScanStatus() const
    {
        const juce::ScopedLock sl (statusLock);
        return status;
    }

    std::vector<LibraryEntry> LibraryManager::scanSampleFolders()
    {
        std::vector<LibraryEntry> found;
        int visited = 0;

        for (const auto& folder : folders)
        {
            if (! folder.isDirectory())
                continue;

            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
            {
                if (threadShouldExit() || static_cast<int> (found.size()) >= maxSampleFiles)
                    return found;

                const auto file = entry.getFile();
                if (++visited % 250 == 0)
                {
                    const juce::ScopedLock sl (statusLock);
                    status.currentItem = file.getParentDirectory().getFullPathName();
                }

                if (const auto kind = sampleKindForExtension (toStd (file.getFileExtension())))
                {
                    // Un SoundFont 2 empieza por "RIFF" ... "sfbk": así se descartan archivos dañados.
                    if (*kind == EntryKind::sf2)
                    {
                        char header[12] {};
                        juce::FileInputStream in (file);
                        if (! in.openedOk() || in.read (header, 12) != 12
                            || std::memcmp (header, "RIFF", 4) != 0 || std::memcmp (header + 8, "sfbk", 4) != 0)
                            continue;
                    }

                    LibraryEntry e;
                    e.kind = *kind;
                    e.name = displayNameFromFileName (toStd (file.getFileName()));
                    e.location = toStd (file.getFullPathName());
                    e.vendor = toStd (file.getParentDirectory().getFileName());
                    found.push_back (std::move (e));
                }
            }
        }

        return found;
    }

    void LibraryManager::removeInnerParts (std::vector<LibraryEntry>& found)
    {
        innerParts.store (0);

        // Muchos SFZ son trozos que otro carga con #include: por sí solos no encuentran sus muestras.
        // Los que sí suenan solos se quedan aunque otro los incluya.
        std::set<std::string> included, silent;
        sfzfile::FileCache cache;
        sfzfile::Document document;

        for (const auto& e : found)
        {
            if (threadShouldExit())
                return;
            if (e.kind != EntryKind::sfz)
                continue;

            {
                const juce::ScopedLock sl (statusLock);
                status.currentItem = fromStd (e.name);
            }

            if (! sfzfile::read (e.location, document, cache))
                continue;

            for (const auto& path : document.includes)
                included.insert (sfzfile::comparablePath (path));
            if (document.availableZones() == 0)
                silent.insert (e.location);
        }

        const auto before = found.size();
        found.erase (std::remove_if (found.begin(), found.end(), [&] (const LibraryEntry& e)
                     {
                         return e.kind == EntryKind::sfz && silent.count (e.location) > 0
                             && included.count (sfzfile::comparablePath (e.location)) > 0;
                     }),
                     found.end());
        innerParts.store (static_cast<int> (before - found.size()));
    }

    void LibraryManager::scanPluginFolders()
    {
        auto searchPath = defaultPluginFolders();
        for (const auto& folder : folders)
            if (folder.isDirectory())
                searchPath.addIfNotAlreadyThere (folder);
        searchPath.removeNonExistentPaths();

        for (auto* format : formatManager.getFormats())
        {
            juce::PluginDirectoryScanner scanner (knownPlugins, *format, searchPath, true, deadMansPedal, false);
            juce::String name;

            while (! threadShouldExit())
            {
                {
                    const juce::ScopedLock sl (statusLock);
                    status.currentItem = scanner.getNextPluginFileThatWillBeScanned();
                    status.progress = scanner.getProgress();
                }

                if (! scanner.scanNextFile (true, name))
                    break;
            }
        }

        // Quitar los plugins que ya no están instalados.
        for (const auto& desc : knownPlugins.getTypes())
        {
            const auto file = fileFromPath (desc.fileOrIdentifier);
            if (file != juce::File() && ! file.exists())
                knownPlugins.removeType (desc);
        }
    }

    void LibraryManager::run()
    {
        auto samples = scanSampleFolders();
        removeInnerParts (samples);
        const bool plugins = scanPluginsRequested.load() && ! threadShouldExit();

        if (plugins)
        {
            const juce::ScopedLock sl (statusLock);
            status.progress = 0.0f;
        }

        if (plugins)
            scanPluginFolders();

        const bool cancelled = threadShouldExit();
        int sfz = 0, sf2 = 0;
        for (const auto& e : samples)
            (e.kind == EntryKind::sfz ? sfz : sf2)++;

        juce::String summary;
        if (cancelled)
            summary = juce::String::fromUTF8 (amt::i18n::tr ("Escaneo cancelado"));
        else
        {
            summary << sfz << " SFZ, " << sf2 << " SoundFont";
            if (plugins)
            {
                int instruments = 0, effects = 0;
                for (const auto& desc : knownPlugins.getTypes())
                    (desc.isInstrument ? instruments : effects)++;
                summary << ", " << instruments << juce::String::fromUTF8 (amt::i18n::tr (" instrumentos VST3 y ")) << effects << juce::String::fromUTF8 (amt::i18n::tr (" efectos VST3"));
            }
            if (const int parts = innerParts.load(); parts > 0)
                summary << juce::String::fromUTF8 (amt::i18n::tr (" (%1 piezas internas de otros SFZ, sin listar)"))
                               .replace ("%1", juce::String (parts));
        }

        std::weak_ptr<bool> weak = alive;
        auto shared = std::make_shared<std::vector<LibraryEntry>> (std::move (samples));

        juce::MessageManager::callAsync ([this, weak, shared, plugins, cancelled, summary]
        {
            if (weak.lock() == nullptr)
                return;

            if (cancelled)
            {
                const juce::ScopedLock sl (statusLock);
                status.scanning = false;
                status.lastSummary = summary;
                sendChangeMessage();
                return;
            }

            finishScan (std::move (*shared), plugins, summary);
        });
    }

    void LibraryManager::finishScan (std::vector<LibraryEntry> samples, bool includedPlugins, const juce::String& summary)
    {
        catalog.replaceKinds ({ EntryKind::sfz, EntryKind::sf2 }, std::move (samples));
        if (includedPlugins)
            catalog.replaceKinds ({ EntryKind::pluginInstrument, EntryKind::pluginEffect }, pluginEntries());

        catalogVersion = currentCatalogVersion;
        save();

        {
            const juce::ScopedLock sl (statusLock);
            status.scanning = false;
            status.progress = 1.0f;
            status.currentItem.clear();
            status.lastSummary = summary;
        }

        sendChangeMessage();
    }

    // -------------------------------------------------------------------------
    // Carga
    // -------------------------------------------------------------------------
    void LibraryManager::loadInstrument (const LibraryEntry& entry, double sampleRate, int blockSize, LoadCallback callback)
    {
        std::weak_ptr<bool> weak = alive;

        if (entry.kind == EntryKind::sfz || entry.kind == EntryKind::sf2)
        {
            const auto file = fileFromPath (fromStd (entry.location));
            if (file == juce::File())
            {
                callback (nullptr, juce::String::fromUTF8 (amt::i18n::tr ("La ruta de la biblioteca no es válida. Vuelve a escanear.")));
                return;
            }
            const auto kind = entry.kind;

            loaderPool.addJob ([weak, file, kind, callback]
            {
                juce::String error;

                // unique_ptr dentro de un shared_ptr: callAsync necesita una función copiable.
                auto holder = std::make_shared<std::unique_ptr<instruments::Instrument>> (
                    kind == EntryKind::sfz ? instruments::createSfzInstrument (file, error)
                                           : instruments::createSf2Instrument (file, error));

                juce::MessageManager::callAsync ([weak, holder, error, callback]
                {
                    if (weak.lock() != nullptr)
                        callback (std::move (*holder), error);
                });
            });
            return;
        }

        if (entry.kind == EntryKind::pluginEffect)
        {
            callback (nullptr, juce::String::fromUTF8 (amt::i18n::tr ("Es un efecto: no se puede tocar como instrumento.")));
            return;
        }

        const auto desc = knownPlugins.getTypeForIdentifierString (fromStd (entry.location));
        if (desc == nullptr)
        {
            callback (nullptr, juce::String::fromUTF8 (amt::i18n::tr ("El plugin ya no está en la lista. Vuelve a escanear.")));
            return;
        }

        const auto identifier = fromStd (entry.location);
        formatManager.createPluginInstanceAsync (*desc, sampleRate, blockSize,
            [weak, callback, identifier] (std::unique_ptr<juce::AudioPluginInstance> plugin, const juce::String& error)
            {
                if (weak.lock() == nullptr)
                    return;

                if (plugin == nullptr)
                {
                    callback (nullptr, error.isNotEmpty() ? error : juce::String::fromUTF8 (amt::i18n::tr ("No se pudo abrir el plugin.")));
                    return;
                }

                callback (instruments::createPluginInstrument (std::move (plugin), identifier), {});
            });
    }
}

namespace amt::library
{
    void LibraryManager::loadEffectPlugin (const juce::String& identifier, double sampleRate, int blockSize,
                                           EffectLoadCallback callback)
    {
        const auto desc = knownPlugins.getTypeForIdentifierString (identifier);
        if (desc == nullptr)
        {
            callback (nullptr, juce::String::fromUTF8 (amt::i18n::tr ("El plugin no está en la biblioteca. Vuelve a escanear los plugins.")));
            return;
        }

        std::weak_ptr<bool> weak = alive;
        formatManager.createPluginInstanceAsync (*desc, sampleRate, blockSize,
            [weak, callback] (std::unique_ptr<juce::AudioPluginInstance> plugin, const juce::String& error)
            {
                if (weak.lock() == nullptr)
                    return;
                if (plugin == nullptr)
                    callback (nullptr, error.isNotEmpty() ? error : juce::String::fromUTF8 (amt::i18n::tr ("No se pudo abrir el plugin.")));
                else
                    callback (std::move (plugin), {});
            });
    }
}

namespace amt::library
{
    juce::String LibraryManager::pluginFileFor (const juce::String& identifier) const
    {
        if (const auto desc = knownPlugins.getTypeForIdentifierString (identifier))
            return desc->fileOrIdentifier;
        return {};
    }
}
