#include "library/PortablePath.h"
#include "core/DataFolder.h"

#include "core/Paths.h"
#include "library/ContentCatalog.h"

#include <algorithm>
#include <vector>

namespace amt::library::portable
{
    namespace
    {
        const juce::String libraryPrefix ("library:");
        const juce::String projectPrefix ("project:");
        const juce::String homePrefix ("home:");

        struct Folders
        {
            juce::CriticalSection lock;
            juce::Array<juce::File> list;
        };

        Folders& registered()
        {
            static Folders f;
            return f;
        }

        juce::String fromStd (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

        /** "C:\..." o "\\servidor\..." en cualquier sistema (los proyectos viajan). */
        bool isWindowsPath (const juce::String& path)
        {
            return (path.length() >= 3 && juce::CharacterFunctions::isLetter (path[0]) && path[1] == ':' && (path[2] == '\\' || path[2] == '/'))
                   || path.startsWith ("\\\\");
        }

        bool isAbsolute (const juce::String& path) { return isFullPath (path) || isWindowsPath (path); }

        /** Ruta relativa con barras normales y sin "..", o vacío si no es segura. */
        juce::String safe (const juce::String& relative)
        {
            return fromStd (safeRelativePath (relative.toStdString(), false));
        }

        juce::String relativeTo (const juce::File& file, const juce::File& folder)
        {
            return safe (file.getRelativePathFrom (folder).replaceCharacter ('\\', '/'));
        }

        juce::File child (const juce::File& folder, const juce::String& relative)
        {
           #if JUCE_WINDOWS
            return folder.getChildFile (relative.replaceCharacter ('/', '\\'));
           #else
            return folder.getChildFile (relative);
           #endif
        }

        /** Lo que va detrás de la carpeta personal en una ruta de cualquier sistema, o vacío. */
        juce::String insideSomeHome (const juce::String& path)
        {
            const auto parts = juce::StringArray::fromTokens (path.replaceCharacter ('\\', '/'), "/", {});
            // "C:", "Users", usuario, resto...   o   "", "home", usuario, resto...
            if (parts.size() < 4 || parts[2].isEmpty())
                return {};
            const bool windows = parts[0].endsWithChar (':') && parts[1].equalsIgnoreCase ("Users");
            const bool other = parts[0].isEmpty() && (parts[1] == "home" || parts[1] == "Users");
            return windows || other ? safe (parts.joinIntoString ("/", 3)) : juce::String();
        }

        /** Lo que va detrás de "AudioMasterTool/Biblioteca/" en una ruta de otro ordenador, o vacío. */
        juce::String insideSomeContentRoot (const juce::String& path)
        {
            const auto text = path.replaceCharacter ('\\', '/');
            const juce::String marker ("/AudioMasterTool/Biblioteca/");
            const int at = text.indexOfIgnoreCase (marker);
            const auto rest = at >= 0 ? safe (text.substring (at + marker.length())) : juce::String();
            return rest.containsChar ('/') ? rest : juce::String();
        }

        juce::File findInLibrary (const juce::String& relative)
        {
            const auto first = relative.upToFirstOccurrenceOf ("/", false, false);
            const auto rest = relative.fromFirstOccurrenceOf ("/", false, false);
            if (first.isEmpty() || rest.isEmpty())
                return {};

            std::vector<juce::String> names { first };
            for (const auto& other : equivalentContentIds (first.toStdString()))
                if (fromStd (other) != first)
                    names.push_back (fromStd (other));

            const auto folders = getLibraryFolders();
            for (const auto& name : names)
            {
                for (const auto& root : contentRoots())
                    if (const auto file = child (root.getChildFile (name), rest); file.existsAsFile())
                        return file;
                for (const auto& folder : folders)
                {
                    if (folder.getFileName().equalsIgnoreCase (name))
                        if (const auto file = child (folder, rest); file.existsAsFile())
                            return file;
                    if (const auto file = child (folder.getChildFile (name), rest); file.existsAsFile())
                        return file;
                }
            }
            return {};
        }
    }

    juce::File contentRoot()
    {
        return amt::folders::root().getChildFile ("Biblioteca");
    }

    juce::Array<juce::File> contentRoots()
    {
        juce::Array<juce::File> roots;
        for (const auto& r : amt::folders::allRoots())
            roots.add (r.getChildFile ("Biblioteca"));
        return roots;
    }

    void setLibraryFolders (const juce::Array<juce::File>& folders)
    {
        auto& r = registered();
        const juce::ScopedLock sl (r.lock);
        r.list = folders;
    }

    juce::Array<juce::File> getLibraryFolders()
    {
        auto& r = registered();
        const juce::ScopedLock sl (r.lock);
        return r.list;
    }

    juce::Array<juce::File> foldersFromLibraryFile (const juce::File& libraryFile)
    {
        juce::Array<juce::File> result;
        if (libraryFile == juce::File() || ! libraryFile.existsAsFile())
            return result;
        const auto xml = juce::XmlDocument::parse (libraryFile);
        if (xml == nullptr || ! xml->hasTagName ("AMTLIBRARY"))
            return result;
        if (const auto* list = xml->getChildByName ("FOLDERS"))
            for (auto* e : list->getChildWithTagNameIterator ("FOLDER"))
                if (const auto folder = fileFromPath (e->getStringAttribute ("path")); folder != juce::File())
                    result.addIfNotAlreadyThere (folder);
        return result;
    }

    bool isPortable (const juce::String& location)
    {
        return location.startsWith (libraryPrefix) || location.startsWith (projectPrefix) || location.startsWith (homePrefix);
    }

    juce::String packageOf (const juce::String& location)
    {
        return location.startsWith (libraryPrefix)
                 ? location.substring (libraryPrefix.length()).upToFirstOccurrenceOf ("/", false, false) : juce::String();
    }

    juce::String toPortable (const juce::String& location, const juce::File& projectFolder)
    {
        if (isPortable (location) || ! isAbsolute (location))
            return location;

        if (isFullPath (location))
        {
            const juce::File file (location);
            if (projectFolder != juce::File() && file.isAChildOf (projectFolder))
                if (const auto relative = relativeTo (file, projectFolder); relative.isNotEmpty())
                    return projectPrefix + relative;

            for (const auto& root : contentRoots())
                if (file.isAChildOf (root))
                    if (const auto relative = relativeTo (file, root); relative.containsChar ('/'))
                        return libraryPrefix + relative;

            // La carpeta más larga manda: con «Muestras» y «Muestras/Pianos» en la biblioteca, «Pianos/...»
            juce::File best;
            for (const auto& folder : getLibraryFolders())
                if (file.isAChildOf (folder) && folder.getFullPathName().length() > best.getFullPathName().length())
                    best = folder;
            if (best != juce::File())
                if (const auto relative = safe (best.getFileName() + "/" + relativeTo (file, best));
                    relative.fromFirstOccurrenceOf ("/", false, false).isNotEmpty())
                    return libraryPrefix + relative;
        }

        if (const auto relative = insideSomeContentRoot (location); relative.isNotEmpty())
            return libraryPrefix + relative;

        if (isFullPath (location))
        {
            const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
            const juce::File file (location);
            if (file.isAChildOf (home))
                if (const auto relative = relativeTo (file, home); relative.isNotEmpty())
                    return homePrefix + relative;
            if (file.existsAsFile())
                return location;        // de este equipo pero de otro usuario (Users/Public): solo vale su ruta completa
        }
        if (const auto relative = insideSomeHome (location); relative.isNotEmpty())
            return homePrefix + relative;
        return location;
    }

    juce::String resolve (const juce::String& stored, const juce::File& projectFolder)
    {
        if (! isPortable (stored))
        {
            if (! isAbsolute (stored))
                return stored;                                  // identificador de un plugin, o vacío
            if (isFullPath (stored) && juce::File (stored).existsAsFile())
                return stored;

            // Ruta completa que aquí no existe: de otro ordenador, o de una biblioteca que se ha movido
            const auto converted = toPortable (stored, projectFolder);
            if (converted.startsWith (libraryPrefix))
                return resolve (converted, projectFolder);

            const auto text = stored.replaceCharacter ('\\', '/');
            for (const auto& folder : getLibraryFolders())
            {
                const auto marker = "/" + folder.getFileName() + "/";
                if (folder.getFileName().isEmpty())
                    continue;
                const int at = text.lastIndexOfIgnoreCase (marker);
                const auto rest = at >= 0 ? safe (text.substring (at + marker.length())) : juce::String();
                if (rest.isNotEmpty())
                    if (const auto file = child (folder, rest); file.existsAsFile())
                        return file.getFullPathName();
            }
            return converted == stored ? stored : resolve (converted, projectFolder);
        }

        const auto relative = safe (stored.fromFirstOccurrenceOf (":", false, false));
        if (relative.isEmpty())
            return stored;                                      // ".." o algo raro: no se busca fuera

        juce::File file;
        if (stored.startsWith (libraryPrefix))
            file = findInLibrary (relative);
        else if (stored.startsWith (projectPrefix))
            file = projectFolder != juce::File() ? child (projectFolder, relative) : juce::File();
        else
            file = child (juce::File::getSpecialLocation (juce::File::userHomeDirectory), relative);
        return file != juce::File() && file.existsAsFile() ? file.getFullPathName() : stored;
    }

    int convertProjectFile (const juce::File& xmlFile, bool write)
    {
        juce::XmlDocument document (xmlFile);
        const auto xml = document.getDocumentElement();
        if (xml == nullptr || document.getLastParseError().isNotEmpty() || ! xml->hasTagName ("AMTPROJECT"))
            return -1;
        // Un archivo cortado puede leerse a medias sin error (ver StudioEngine::openProject): no se toca
        const auto ending = xmlFile.loadFileAsString().trimEnd();
        if (! (ending.endsWith ("</AMTPROJECT>") || ending.endsWith ("/>")))
            return -1;

        // Una copia de seguridad está una carpeta más adentro que su proyecto
        auto projectFolder = xmlFile.getParentDirectory();
        if (projectFolder.getFileName() == "Copias de seguridad")
            projectFolder = projectFolder.getParentDirectory();

        int changed = 0;
        for (auto* track : xml->getChildWithTagNameIterator ("TRACK"))
            for (auto* instrument : track->getChildWithTagNameIterator ("INSTRUMENT"))
            {
                const auto before = instrument->getStringAttribute ("location");
                const auto after = toPortable (before, projectFolder);
                if (after != before)
                {
                    instrument->setAttribute ("location", after);
                    ++changed;
                }
            }
        if (changed == 0 || ! write)
            return changed;

        xml->setAttribute ("version", std::max (projectVersionWithPortablePaths, xml->getIntAttribute ("version", 1)));
        juce::TemporaryFile temp (xmlFile);
        if (! xml->writeTo (temp.getFile()))
            return -1;
        const auto check = juce::XmlDocument::parse (temp.getFile());      // lo escrito se lee y es lo mismo
        if (check == nullptr || ! check->isEquivalentTo (xml.get(), true) || ! temp.overwriteTargetFileWithTemporary())
            return -1;
        return changed;
    }
}
