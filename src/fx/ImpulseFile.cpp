#include "fx/ImpulseFile.h"

#include "i18n/I18n.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <map>
#include <mutex>

namespace amt::fx
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        struct Cached
        {
            juce::int64 modified = 0, size = 0;
            std::weak_ptr<const dsp::fx::Impulse> impulse;
        };
    }

    juce::String impulsePatterns() { return "*.wav;*.aif;*.aiff;*.flac;*.ogg"; }

    std::shared_ptr<const dsp::fx::Impulse> loadImpulse (const juce::File& file, juce::String& error)
    {
        if (file == juce::File() || ! file.existsAsFile())
        {
            error = u ("No se encuentra el archivo de la respuesta al impulso.");
            return nullptr;
        }
        static std::mutex lock;
        static std::map<juce::String, Cached> cache;
        const auto modified = file.getLastModificationTime().toMilliseconds(), size = file.getSize();
        const std::lock_guard<std::mutex> guard (lock);
        std::erase_if (cache, [] (const auto& entry) { return entry.second.impulse.expired(); });
        if (const auto it = cache.find (file.getFullPathName()); it != cache.end() && it->second.modified == modified && it->second.size == size)
            if (auto shared = it->second.impulse.lock())
                return shared;

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->sampleRate < 8000.0 || reader->sampleRate > 768000.0 || reader->numChannels == 0 || reader->lengthInSamples <= 0)
        {
            error = u ("No es un archivo de audio que se pueda leer: ") + file.getFileName();
            return nullptr;
        }
        // Lo que se usa, y algo más por si empieza con silencio. En cuatro canales (sala «true stereo») valen los dos primeros
        const auto length = static_cast<int> (std::min<juce::int64> (reader->lengthInSamples, static_cast<juce::int64> ((dsp::fx::maxImpulseSeconds + 4.0) * reader->sampleRate)));
        const int channels = static_cast<int> (std::min (2u, reader->numChannels));
        juce::AudioBuffer<float> buffer (channels, length);
        if (! reader->read (&buffer, 0, length, 0, true, channels > 1))
        {
            error = u ("No se ha podido leer: ") + file.getFileName();
            return nullptr;
        }
        if (buffer.getMagnitude (0, length) <= 1.0e-9f)
        {
            error = u ("El archivo está en silencio: ") + file.getFileName();
            return nullptr;
        }
        auto impulse = std::make_shared<dsp::fx::Impulse>();
        impulse->sampleRate = reader->sampleRate;
        for (int c = 0; c < channels; ++c)
            impulse->channels.emplace_back (buffer.getReadPointer (c), buffer.getReadPointer (c) + length);
        cache[file.getFullPathName()] = { modified, size, impulse };
        return impulse;
    }
}
