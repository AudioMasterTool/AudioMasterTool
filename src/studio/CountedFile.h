#pragma once

#include <juce_core/juce_core.h>

#include <functional>
#include <memory>
#include <utility>

namespace amt::studio
{
    /** Un archivo del zip: cuenta lo leído y, al cancelar, hace fallar la compresión. */
    class CountedFile final : public juce::InputStream
    {
    public:
        CountedFile (const juce::File& f, std::function<bool (int)> onRead) : file (f), read_ (std::move (onRead)) {}

        juce::int64 getTotalLength() override { return open() ? stream->getTotalLength() : 0; }
        bool isExhausted() override           { return ! failed && open() && stream->isExhausted(); }
        juce::int64 getPosition() override    { return stream != nullptr ? stream->getPosition() : 0; }
        bool setPosition (juce::int64 p) override { return open() && stream->setPosition (p); }
        int read (void* dest, int count) override
        {
            if (failed || ! open())
                return -1;
            const int n = stream->read (dest, count);
            if (n < 0 || ! read_ (n))
                failed = true;
            return failed ? -1 : n;
        }

    private:
        /** Se abre al llegar su turno: un proyecto puede tener más archivos de los que Windows deja abiertos. */
        bool open()
        {
            if (stream == nullptr && ! failed)
            {
                stream = file.createInputStream();
                failed = stream == nullptr;
            }
            return ! failed;
        }
        juce::File file;
        std::function<bool (int)> read_;
        std::unique_ptr<juce::FileInputStream> stream;
        bool failed = false;
    };
}
