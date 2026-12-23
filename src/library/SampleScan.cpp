#include "library/SampleScan.h"

#include "sfz/SfzFile.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace amt::library
{
    namespace
    {
        constexpr int maxSampleFiles = 50000;

        std::string toStd (const juce::String& s) { return s.toStdString(); }

        /** Muchos SFZ son trozos que otro carga con #include: por sí solos no encuentran sus muestras. Los que sí suenan solos se quedan. */
        void removeInnerParts (SampleScan& scan, const std::function<bool (const juce::String&)>& keepGoing)
        {
            std::set<std::string> included, silent;
            sfzfile::FileCache cache;
            sfzfile::Document document;

            for (const auto& e : scan.entries)
            {
                if (e.kind != EntryKind::sfz)
                    continue;
                if (! keepGoing (juce::String::fromUTF8 (e.name.c_str())))
                {
                    scan.cancelled = true;
                    return;
                }
                if (! sfzfile::read (e.location, document, cache))
                    continue;
                for (const auto& path : document.includes)
                    included.insert (sfzfile::comparablePath (path));
                if (document.availableZones() == 0)
                    silent.insert (e.location);
            }

            const auto before = scan.entries.size();
            scan.entries.erase (std::remove_if (scan.entries.begin(), scan.entries.end(), [&] (const LibraryEntry& e)
                                {
                                    return e.kind == EntryKind::sfz && silent.count (e.location) > 0
                                        && included.count (sfzfile::comparablePath (e.location)) > 0;
                                }),
                                scan.entries.end());
            scan.innerParts = static_cast<int> (before - scan.entries.size());
        }
    }

    SampleScan scanSamples (const juce::Array<juce::File>& folders, const std::function<bool (const juce::String&)>& keepGoing)
    {
        SampleScan scan;
        std::set<std::string> seen;         // una carpeta dentro de otra no repite sus instrumentos
        int visited = 0;
        for (const auto& folder : folders)
        {
            if (! folder.isDirectory())
                continue;
            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
            {
                if (static_cast<int> (scan.entries.size()) >= maxSampleFiles)
                    break;
                const auto file = entry.getFile();
                if (++visited % 250 == 0 && ! keepGoing (file.getParentDirectory().getFullPathName()))
                {
                    scan.cancelled = true;
                    return scan;
                }
                const auto kind = sampleKindForExtension (toStd (file.getFileExtension()));
                if (! kind || ! seen.insert (toStd (file.getFullPathName())).second)
                    continue;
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
                scan.entries.push_back (std::move (e));
            }
        }
        removeInnerParts (scan, keepGoing);
        return scan;
    }
}
