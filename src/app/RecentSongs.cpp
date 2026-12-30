#include "app/RecentSongs.h"

#include "core/Paths.h"

#include <algorithm>

namespace amt::app
{
    namespace
    {
        constexpr const char* lastKey = "studio.lastProject";
        constexpr const char* recentKey = "studio.recent";
        constexpr const char* hiddenKey = "studio.recent.hidden";
        constexpr int maxRemembered = 30;

        juce::StringArray lines (const juce::PropertiesFile& settings, const char* key)
        {
            auto list = juce::StringArray::fromLines (settings.getValue (key));
            list.removeEmptyStrings();
            return list;
        }
    }

    bool isSongFolder (const juce::File& folder)
    {
        return folder != juce::File() && folder.getChildFile ("project.xml").existsAsFile();
    }

    std::vector<RecentSong> recentSongs (const juce::PropertiesFile& settings, const juce::Array<juce::File>& projectsFolders, size_t max)
    {
        const auto hidden = lines (settings, hiddenKey);
        std::vector<RecentSong> songs;
        const auto add = [&songs, &hidden] (const juce::File& folder)
        {
            if (! isSongFolder (folder) || hidden.contains (folder.getFullPathName())
                || std::any_of (songs.begin(), songs.end(), [&folder] (const RecentSong& s) { return s.folder == folder; }))
                return;
            songs.push_back ({ folder, folder.getChildFile ("project.xml").getLastModificationTime() });
        };
        add (lastSong (settings));
        for (const auto& path : lines (settings, recentKey))
            add (fileFromPath (path));
        for (const auto& projects : projectsFolders)
            for (const auto& folder : projects.findChildFiles (juce::File::findDirectories, false))
                add (folder);
        std::stable_sort (songs.begin(), songs.end(), [] (const RecentSong& a, const RecentSong& b) { return a.used > b.used; });
        if (songs.size() > max)
            songs.resize (max);
        return songs;
    }

    void rememberSong (juce::PropertiesFile& settings, const juce::File& folder)
    {
        const auto path = folder.getFullPathName();
        settings.setValue (lastKey, path);
        auto list = lines (settings, recentKey);
        list.removeString (path);
        list.insert (0, path);
        list.removeRange (maxRemembered, list.size());
        settings.setValue (recentKey, list.joinIntoString ("\n"));
        auto hidden = lines (settings, hiddenKey);
        if (hidden.contains (path))
        {
            hidden.removeString (path);
            settings.setValue (hiddenKey, hidden.joinIntoString ("\n"));
        }
    }

    void forgetSong (juce::PropertiesFile& settings, const juce::File& folder)
    {
        const auto path = folder.getFullPathName();
        auto list = lines (settings, recentKey);
        list.removeString (path);
        settings.setValue (recentKey, list.joinIntoString ("\n"));
        auto hidden = lines (settings, hiddenKey);
        hidden.addIfNotAlreadyThere (path);
        settings.setValue (hiddenKey, hidden.joinIntoString ("\n"));
        if (lastSong (settings) == folder)
            settings.removeValue (lastKey);
    }

    juce::File lastSong (const juce::PropertiesFile& settings)
    {
        const auto folder = fileFromPath (settings.getValue (lastKey));
        return isSongFolder (folder) ? folder : juce::File();
    }
}
