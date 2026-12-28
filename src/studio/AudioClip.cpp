#include "studio/AudioClip.h"
#include "i18n/I18n.h"
#include "dsp/Resampler.h"

#include <cmath>

namespace amt::studio
{
    juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& input, double fromRate, double toRate)
    {
        if (fromRate <= 0.0 || toRate <= 0.0 || std::abs (fromRate - toRate) < 1.0e-6)
            return input;

        // Conversor con filtro antialias: lo que no cabe a la frecuencia nueva se quita, no se pliega.
        const dsp::Resampler resampler (fromRate, toRate);
        const auto outLength = static_cast<int> (resampler.outputLength (input.getNumSamples()));
        juce::AudioBuffer<float> output (input.getNumChannels(), outLength);
        for (int ch = 0; ch < input.getNumChannels(); ++ch)
            resampler.process (input.getReadPointer (ch), input.getNumSamples(), output.getWritePointer (ch), outLength);
        return output;
    }

    void computePeaks (ClipData& clip)
    {
        const auto length = clip.length();
        const auto bins = static_cast<size_t> ((length + ClipData::samplesPerPeak - 1) / ClipData::samplesPerPeak);
        clip.peakMin.assign (bins, 0.0f);
        clip.peakMax.assign (bins, 0.0f);
        const int channels = clip.audio.getNumChannels();

        for (size_t b = 0; b < bins; ++b)
        {
            const auto start = static_cast<int> (b) * ClipData::samplesPerPeak;
            const int count = static_cast<int> (std::min<std::int64_t> (ClipData::samplesPerPeak, length - start));
            float lo = 0.0f, hi = 0.0f;
            for (int i = 0; i < count; ++i)
            {
                float v = 0.0f;
                for (int ch = 0; ch < channels; ++ch)
                    v += clip.audio.getSample (ch, start + i);
                v /= static_cast<float> (std::max (1, channels));
                lo = std::min (lo, v);
                hi = std::max (hi, v);
            }
            clip.peakMin[b] = lo;
            clip.peakMax[b] = hi;
        }
    }

    std::shared_ptr<ClipData> loadClip (juce::AudioFormatManager& formats, const juce::File& file,
                                        double targetSampleRate, std::int64_t skipSamples, juce::String& error)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr)
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("No se puede leer el audio: ")) + file.getFileName();
            return nullptr;
        }

        if (reader->sampleRate <= 0.0 || reader->numChannels == 0)
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("El archivo no tiene audio válido: ")) + file.getFileName();
            return nullptr;
        }

        const auto maxSamples = static_cast<std::int64_t> (maxClipMinutes * 60.0 * reader->sampleRate);
        skipSamples = juce::jlimit<std::int64_t> (0, reader->lengthInSamples, skipSamples);
        const auto available = reader->lengthInSamples - skipSamples;
        if (available > maxSamples)
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("El audio dura más de ")) + juce::String (static_cast<int> (maxClipMinutes))
                  + juce::String::fromUTF8 (amt::i18n::tr (" minutos: ")) + file.getFileName();
            return nullptr;
        }

        const int channels = static_cast<int> (std::min (2u, reader->numChannels));
        juce::AudioBuffer<float> raw (channels, static_cast<int> (std::max<std::int64_t> (1, available)));
        raw.clear();
        if (available > 0 && ! reader->read (&raw, 0, static_cast<int> (available), skipSamples, true, channels > 1))
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("Error al leer el audio: ")) + file.getFileName();
            return nullptr;
        }

        // Archivos con más de 2 canales: se quedan los dos primeros.
        auto clip = std::make_shared<ClipData>();
        clip->file = file;
        clip->sampleRate = targetSampleRate;
        clip->audio = resample (raw, reader->sampleRate, targetSampleRate);
        if (available <= 0)
            clip->audio.setSize (channels, 0);
        computePeaks (*clip);
        return clip;
    }

    std::unique_ptr<juce::AudioFormatWriter> createWavWriter (const juce::File& file, double sampleRate, int channels,
                                                              bool floatingPoint)
    {
        file.getParentDirectory().createDirectory();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        if (! static_cast<juce::FileOutputStream*> (stream.get())->openedOk())
            return nullptr;
        static_cast<juce::FileOutputStream*> (stream.get())->setPosition (0);
        static_cast<juce::FileOutputStream*> (stream.get())->truncate();

        juce::WavAudioFormat wav;
        auto options = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate)
                                                      .withNumChannels (channels)
                                                      .withBitsPerSample (floatingPoint ? 32 : 24);
        if (floatingPoint)
            options = options.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        return wav.createWriterFor (stream, options);
    }

    std::unique_ptr<juce::AudioFormatWriter> createExportWavWriter (const juce::File& file, double sampleRate, int channels, int bits)
    {
        if (bits == 32)
            return createWavWriter (file, sampleRate, channels, true);
        file.getParentDirectory().createDirectory();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        if (! static_cast<juce::FileOutputStream*> (stream.get())->openedOk())
            return nullptr;
        static_cast<juce::FileOutputStream*> (stream.get())->setPosition (0);
        static_cast<juce::FileOutputStream*> (stream.get())->truncate();
        juce::WavAudioFormat wav;
        return wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate)
                                                .withNumChannels (channels).withBitsPerSample (bits == 16 ? 16 : 24));
    }

    juce::String writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate, bool floatingPoint)
    {
        auto writer = createWavWriter (file, sampleRate, audio.getNumChannels(), floatingPoint);
        if (writer == nullptr)
            return juce::String::fromUTF8 (amt::i18n::tr ("No se puede crear el archivo: ")) + file.getFullPathName();
        if (! writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()))
            return juce::String::fromUTF8 (amt::i18n::tr ("Error al escribir: ")) + file.getFullPathName();
        return {};
    }

    // =====================================================================================
    std::shared_ptr<ClipData> makeMidiClip (MidiSequence sequence, double sampleRate)
    {
        sequence.normalise();
        auto clip = std::make_shared<ClipData>();
        clip->sampleRate = sampleRate;
        // Al menos una muestra: una toma vacía también se puede colocar y dibujar. El margen evita que el error
        // de coma flotante de muestras -> segundos -> muestras añada una muestra (132413 / 48000 · 48000 = 132413,000…01).
        clip->midiLength = std::max<std::int64_t> (1, static_cast<std::int64_t> (std::ceil (sequence.length * sampleRate - 1.0e-6)));
        clip->midi = std::make_shared<const MidiSequence> (std::move (sequence));
        return clip;
    }

    std::shared_ptr<ClipData> loadMidiClip (const juce::File& file, double sampleRate, juce::String& error)
    {
        if (! file.existsAsFile())
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("No existe el archivo: ")) + file.getFullPathName();
            return nullptr;
        }
        if (file.getSize() > 16 * 1024 * 1024)
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("El archivo MIDI es demasiado grande: ")) + file.getFileName();
            return nullptr;
        }
        juce::MemoryBlock data;
        if (! file.loadFileAsData (data))
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("No se puede leer ")) + file.getFullPathName();
            return nullptr;
        }
        MidiSequence seq;
        std::string why;
        if (! readSequenceMidi (static_cast<const std::uint8_t*> (data.getData()), data.getSize(), seq, why, nullptr, true))
        {
            error = file.getFileName() + ": " + juce::String::fromUTF8 (why.c_str());
            return nullptr;
        }
        auto clip = makeMidiClip (std::move (seq), sampleRate);
        clip->file = file;
        return clip;
    }

    juce::String writeMidiClip (const juce::File& file, const MidiSequence& sequence, const TempoMap& tempoMap, double originSeconds, int channel)
    {
        const auto bytes = writeSequenceMidi (sequence, tempoMap, originSeconds, channel);
        juce::TemporaryFile temp (file);
        if (! temp.getFile().replaceWithData (bytes.data(), bytes.size()) || ! temp.overwriteTargetFileWithTemporary())
            return juce::String::fromUTF8 (amt::i18n::tr ("No se puede escribir ")) + file.getFullPathName();
        return {};
    }
}
