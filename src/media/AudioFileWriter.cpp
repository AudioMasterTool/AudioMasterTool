#include "media/AudioFileWriter.h"
#include "i18n/I18n.h"

#include "dsp/Mastering.h"
#include "modules/converter/FfmpegTools.h"

#include <algorithm>

namespace amt::media
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        juce::String writeWithJuce (const std::vector<std::vector<float>>& audio, double sampleRate, const juce::File& target,
                                    bool flac, int bits)
        {
            const auto samples = audio.empty() ? 0 : static_cast<int> (audio[0].size());
            juce::AudioBuffer<float> buffer (static_cast<int> (audio.size()), samples);
            for (size_t c = 0; c < audio.size(); ++c)
                buffer.copyFrom (static_cast<int> (c), 0, audio[c].data(), samples);
            std::unique_ptr<juce::AudioFormat> fmt;
            if (flac)
                fmt = std::make_unique<juce::FlacAudioFormat>();
            else
                fmt = std::make_unique<juce::WavAudioFormat>();
            target.deleteFile();
            auto file = std::make_unique<juce::FileOutputStream> (target);
            if (! file->openedOk())
                return u ("No se puede escribir ") + target.getFullPathName();
            std::unique_ptr<juce::OutputStream> stream (file.release());
            const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate)
                                                                .withNumChannels (buffer.getNumChannels())
                                                                .withBitsPerSample (bits);
            auto writer = fmt->createWriterFor (stream, options);
            if (writer == nullptr)
                return u ("Formato no admitido para esta frecuencia de muestreo.");
            if (! writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples()))
                return u ("Error al escribir ") + target.getFullPathName();
            return {};
        }
    }

    juce::String extensionFor (AudioFileFormat format)
    {
        return format == AudioFileFormat::flac ? ".flac" : format == AudioFileFormat::mp3 ? ".mp3" : ".wav";
    }

    juce::String labelFor (AudioFileFormat format)
    {
        switch (format)
        {
            case AudioFileFormat::wav24: return u ("WAV 24 bits");
            case AudioFileFormat::wav16: return u ("WAV 16 bits (CD)");
            case AudioFileFormat::flac:  return u ("FLAC");
            case AudioFileFormat::mp3:   return u ("MP3 320 kbit/s");
        }
        return {};
    }

    AudioFileFormat formatForFile (const juce::File& file)
    {
        const auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".flac")
            return AudioFileFormat::flac;
        if (ext == ".mp3")
            return AudioFileFormat::mp3;
        return AudioFileFormat::wav24;
    }

    juce::String writeAudioFile (std::vector<std::vector<float>> audio, double sampleRate, const juce::File& output,
                                 AudioFileFormat format, const std::function<bool (double)>& progress, juce::String* notice, const juce::File& ffmpegFolder)
    {
        if (audio.empty() || audio[0].empty())
            return u ("No hay audio que guardar.");
        if (format == AudioFileFormat::wav16)
            dsp::mastering::addDither (audio, 16);

        const auto temp = output.getSiblingFile (output.getFileNameWithoutExtension() + ".amtpart.wav");
        const bool flac = format == AudioFileFormat::flac;
        const auto staging = flac ? output.getSiblingFile (output.getFileNameWithoutExtension() + ".amtpart.flac") : temp;
        if (auto error = writeWithJuce (audio, sampleRate, staging, flac, format == AudioFileFormat::wav16 ? 16 : 24); error.isNotEmpty())
        {
            staging.deleteFile();
            return error;
        }
        if (progress && ! progress (0.8))
        {
            staging.deleteFile();
            return u ("Cancelado.");
        }

        if (format != AudioFileFormat::mp3)
        {
            output.deleteFile();
            if (! staging.moveFileTo (output))
            {
                staging.deleteFile();
                return u ("No se puede sustituir ") + output.getFullPathName();
            }
            if (progress)
                progress (1.0);
            return {};
        }

        const auto tools = modules::converter::locateTools (ffmpegFolder);
        if (! tools.isValid())
        {
            // Nunca encima de un WAV que ya exista con ese nombre
            auto kept = output.withFileExtension ("wav");
            if (kept.exists())
                kept = kept.getNonexistentSibling (true);
            if (! temp.moveFileTo (kept))
            {
                temp.deleteFile();
                return u ("No se puede guardar ") + kept.getFullPathName();
            }
            if (notice != nullptr)
                *notice = u ("No se encuentra FFmpeg para el MP3. Se ha guardado en WAV: ") + kept.getFullPathName();
            return {};
        }
        const auto mp3Temp = output.getSiblingFile (output.getFileNameWithoutExtension() + ".amtpart.mp3");
        modules::converter::ConversionRequest request;
        request.ffmpeg = tools.ffmpeg;
        request.input = temp;
        request.output = mp3Temp;
        request.settings.format = convert::OutputFormat::mp3;
        request.settings.quality = convert::defaultQuality (convert::OutputFormat::mp3);
        const auto labels = convert::qualityLabels (convert::OutputFormat::mp3);
        for (size_t i = 0; i < labels.size(); ++i)
            if (juce::String::fromUTF8 (labels[i].c_str()).contains ("320"))
                request.settings.quality = static_cast<int> (i);
        request.durationSeconds = static_cast<double> (audio[0].size()) / sampleRate;
        modules::converter::ProcessRegistry registry;
        const auto outcome = modules::converter::runConversion (request, registry, [&] (double fraction, double)
        {
            if (progress && ! progress (0.8 + 0.2 * std::max (0.0, fraction)))
                registry.cancelAll();
        });
        temp.deleteFile();
        if (outcome.result != modules::converter::ConversionOutcome::Result::done)
        {
            mp3Temp.deleteFile();
            return outcome.result == modules::converter::ConversionOutcome::Result::cancelled ? u ("Cancelado.") : outcome.message;
        }
        output.deleteFile();
        if (! mp3Temp.moveFileTo (output))
        {
            mp3Temp.deleteFile();
            return u ("No se puede sustituir ") + output.getFullPathName();
        }
        return {};
    }
}
