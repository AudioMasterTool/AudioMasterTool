#include "studio/ClipCache.h"

#include <cmath>
#include <mutex>

namespace amt::studio
{
    namespace
    {
        std::mutex folderLock;
        juce::File otherFolder;
        constexpr int peaksMagic = 0x31504d41;       // «AMP1»
    }

    juce::File ClipCache::folder()
    {
        {
            const std::lock_guard guard (folderLock);
            if (otherFolder != juce::File())
                return otherFolder;
        }
       #if JUCE_WINDOWS
        const auto base = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);      // no viaja con el perfil
       #else
        const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #endif
        return base.getChildFile ("AudioMasterTool").getChildFile ("cache").getChildFile ("tomas");
    }

    void ClipCache::setFolder (const juce::File& other)
    {
        const std::lock_guard guard (folderLock);
        otherFolder = other;
    }

    juce::String ClipCache::describe (const juce::File& file, double sampleRate)
    {
        return file.getFullPathName() + "|" + juce::String (file.getSize()) + "|" + juce::String (file.getLastModificationTime().toMilliseconds())
               + "|" + juce::String (sampleRate, 3);
    }

    juce::File ClipCache::entry (const juce::File& file, double sampleRate, const char* extension)
    {
        return folder().getChildFile (juce::String::toHexString (describe (file, sampleRate).hashCode64()) + extension);
    }

    juce::File ClipCache::converted (juce::AudioFormatManager& formats, const juce::File& file, double sampleRate)
    {
        const auto copy = entry (file, sampleRate, ".wav");
        if (copy.existsAsFile())
        {
            copy.setLastModificationTime (juce::Time::getCurrentTime());
            return copy;
        }
        if (! copy.getParentDirectory().createDirectory())
            return {};
        return convertToWav (formats, file, copy, sampleRate, true).isEmpty() ? copy : juce::File();
    }

    bool ClipCache::loadPeaks (ClipData& clip)
    {
        const auto file = entry (clip.file, clip.sampleRate, ".picos");
        const auto bins = static_cast<size_t> ((clip.length() + ClipData::samplesPerPeak - 1) / ClipData::samplesPerPeak);
        juce::FileInputStream in (file);
        if (! in.openedOk() || in.readInt() != peaksMagic || in.readString() != describe (clip.file, clip.sampleRate)
            || in.readInt64() != clip.length() || in.getTotalLength() - in.getPosition() != static_cast<juce::int64> (bins * 2 * sizeof (float)))
            return false;
        std::vector<float> low (bins), high (bins);
        const auto bytes = static_cast<int> (bins * sizeof (float));
        if (in.read (low.data(), bytes) != bytes || in.read (high.data(), bytes) != bytes)
            return false;
        // Estropeado: que no llegue al dibujo un valor imposible
        for (size_t b = 0; b < bins; ++b)
            if (! std::isfinite (low[b]) || ! std::isfinite (high[b]))
                return false;
        clip.peakMin = std::move (low);
        clip.peakMax = std::move (high);
        file.setLastModificationTime (juce::Time::getCurrentTime());
        return true;
    }

    void ClipCache::savePeaks (const ClipData& clip)
    {
        const auto file = entry (clip.file, clip.sampleRate, ".picos");
        if (! file.getParentDirectory().createDirectory())
            return;
        const juce::TemporaryFile temp (file);
        {
            juce::FileOutputStream out (temp.getFile());
            const auto bytes = clip.peakMin.size() * sizeof (float);
            if (! out.openedOk() || ! out.writeInt (peaksMagic) || ! out.writeString (describe (clip.file, clip.sampleRate)) || ! out.writeInt64 (clip.length())
                || ! out.write (clip.peakMin.data(), bytes) || ! out.write (clip.peakMax.data(), bytes))
                return;
        }
        temp.overwriteTargetFileWithTemporary();
    }

    void ClipCache::clean (int days)
    {
        const auto limit = juce::Time::getCurrentTime() - juce::RelativeTime::days (days);
        for (const auto& entry : juce::RangedDirectoryIterator (folder(), false, "*.wav;*.picos", juce::File::findFiles))
            if (entry.getFile().getLastModificationTime() < limit)
                entry.getFile().deleteFile();
    }
}
