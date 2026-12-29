#include "studio/ClipStream.h"

#include <algorithm>

namespace amt::studio
{
    namespace
    {
        std::unique_ptr<juce::AudioFormatReader> openDirect (const juce::File& file)
        {
            const auto with = [&file] (juce::AudioFormat&& format) -> std::unique_ptr<juce::AudioFormatReader>
            {
                auto input = file.createInputStream();
                return input == nullptr ? nullptr : std::unique_ptr<juce::AudioFormatReader> (format.createReaderFor (input.release(), true));
            };
            auto reader = with (juce::WavAudioFormat());
            return reader != nullptr ? std::move (reader) : with (juce::AiffAudioFormat());
        }
    }

    ClipStream::ClipStream (const juce::File& f, std::unique_ptr<juce::AudioFormatReader> r)
        : frames (r->lengthInSamples), channels (static_cast<int> (std::min (2u, r->numChannels))), rate (r->sampleRate),
          slots (static_cast<size_t> ((r->lengthInSamples + blockFrames - 1) / blockFrames)),
          wanted (slots.size()), file (f)
    {
    }

    std::shared_ptr<ClipStream> ClipStream::open (const juce::File& file)
    {
        auto reader = openDirect (file);
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0 || reader->sampleRate <= 0.0)
            return nullptr;
        return std::shared_ptr<ClipStream> (new ClipStream (file, std::move (reader)));
    }

    ClipStream::~ClipStream()
    {
        for (auto& slot : slots)
            delete slot.load();
    }

    std::unique_ptr<juce::AudioFormatReader> ClipStream::openAgain (const juce::File& from) const
    {
        auto again = openDirect (from);
        // Otro archivo con el mismo nombre no vale: sería leer fuera o a otra velocidad
        if (again != nullptr && (again->lengthInSamples < frames || static_cast<int> (std::min (2u, again->numChannels)) != channels))
            again.reset();
        return again;
    }

    std::unique_ptr<ClipStream::Block> ClipStream::readBlock (std::int64_t block)
    {
        const auto from = block * blockFrames;
        auto data = std::make_unique<Block> (channels, static_cast<int> (std::min<std::int64_t> (blockFrames, frames - from)));
        if (reader == nullptr)
            reader = openAgain (file);
        if (reader == nullptr || ! reader->read (data.get(), 0, data->getNumSamples(), from, true, channels > 1))
        {
            reader.reset();
            data->clear();
            failed.store (true);
        }
        return data;
    }

    bool ClipStream::read (Block& destination, std::int64_t from, int count) const
    {
        const auto own = openAgain (getFile());
        return own != nullptr && own->read (&destination, 0, count, from, true, channels > 1);
    }

    void ClipStream::load (std::int64_t block)
    {
        if (isLoaded (block))
            return;
        std::unique_ptr<Block> data;
        {
            const std::lock_guard guard (lock);
            if (! active)
                return;
            data = readBlock (block);
        }
        present.push_back (block);
        slots[static_cast<size_t> (block)].store (data.release(), std::memory_order_seq_cst);
    }

    std::unique_ptr<ClipStream::Block> ClipStream::unload (std::int64_t block)
    {
        std::erase (present, block);
        return std::unique_ptr<Block> (slots[static_cast<size_t> (block)].exchange (nullptr, std::memory_order_seq_cst));
    }

    std::shared_ptr<const ClipStream::Block> ClipStream::wait (std::int64_t block)
    {
        const std::lock_guard guard (lock);
        auto it = std::find_if (kept.begin(), kept.end(), [block] (const Kept& k) { return k.index == block; });
        if (it == kept.end())
        {
            if (kept.size() >= maxKept)
                kept.pop_back();
            it = kept.insert (kept.begin(), { block, readBlock (block) });
        }
        else
        {
            std::rotate (kept.begin(), it, it + 1);
            it = kept.begin();
        }
        return it->block;
    }

    juce::File ClipStream::getFile() const
    {
        const std::lock_guard guard (lock);
        return file;
    }

    void ClipStream::relocate (const juce::File& copy)
    {
        const std::lock_guard guard (lock);
        file = copy;
        reader.reset();
    }

    void ClipStream::trim()
    {
        const std::lock_guard guard (lock);
        kept.clear();
    }

    void ClipStream::setActive (bool shouldBeActive)
    {
        const std::lock_guard guard (lock);
        active = shouldBeActive;
        if (! active)
        {
            reader.reset();
            kept.clear();
        }
    }
}
