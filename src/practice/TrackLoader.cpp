#include "practice/TrackLoader.h"
#include "i18n/I18n.h"

#include "modules/converter/FfmpegTools.h"

namespace amt::practice
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        std::unique_ptr<Track> readWith (juce::AudioFormatReader& reader, juce::String& error)
        {
            if (reader.sampleRate < 8000.0 || reader.sampleRate > 384000.0 || reader.numChannels == 0)
            {
                error = u ("El archivo de audio no es válido.");
                return nullptr;
            }
            const double seconds = static_cast<double> (reader.lengthInSamples) / reader.sampleRate;
            if (seconds > maxTrackMinutes * 60.0)
            {
                error = u ("La canción dura más de ") + juce::String (static_cast<int> (maxTrackMinutes)) + u (" minutos.");
                return nullptr;
            }
            if (reader.lengthInSamples < static_cast<juce::int64> (reader.sampleRate * 0.1))
            {
                error = u ("El archivo está vacío o es demasiado corto.");
                return nullptr;
            }
            auto track = std::make_unique<Track>();
            track->sampleRate = reader.sampleRate;
            const int length = static_cast<int> (reader.lengthInSamples);
            track->audio.setSize (2, length);
            if (! reader.read (&track->audio, 0, length, 0, true, true))
            {
                error = u ("No se pudo leer el audio.");
                return nullptr;
            }
            if (reader.numChannels == 1)
            {
                track->audio.copyFrom (1, 0, track->audio, 0, 0, length);
                track->originalChannels = 1;
            }
            return track;
        }
    }

    juce::String trackPatterns()
    {
        return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.aac;*.opus;*.wma;*.mp4;*.mkv;*.webm;*.mov;*.avi";
    }

    std::unique_ptr<Track> loadTrack (const juce::File& file, const juce::File& ffmpegFolder, juce::String& error,
                                      const std::function<bool()>& shouldStop)
    {
        if (! file.existsAsFile())
        {
            error = u ("No existe el archivo.");
            return nullptr;
        }

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<Track> track;
        if (std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor (file) })
        {
            track = readWith (*reader, error);
            if (track == nullptr)
                return nullptr;
        }
        else
        {
            // Otros formatos: FFmpeg a WAV de 32 bits en coma flotante
            const auto tools = modules::converter::locateTools (ffmpegFolder);
            if (! tools.isValid())
            {
                error = u ("Este formato necesita FFmpeg, que no se ha encontrado. Indica su carpeta en el Conversor.");
                return nullptr;
            }
            const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getNonexistentChildFile ("amt-practica", ".wav", false);
            juce::ChildProcess process;
            const juce::StringArray args { tools.ffmpeg.getFullPathName(), "-nostdin", "-v", "error", "-y",
                                           "-i", file.getFullPathName(), "-vn", "-ac", "2", "-c:a", "pcm_f32le",
                                           "-f", "wav", temp.getFullPathName() };
            if (! process.start (args, juce::ChildProcess::wantStdErr))
            {
                error = u ("No se pudo ejecutar FFmpeg.");
                return nullptr;
            }
            const auto started = juce::Time::getMillisecondCounter();
            while (process.isRunning())
            {
                if ((shouldStop && shouldStop()) || juce::Time::getMillisecondCounter() - started > 10u * 60u * 1000u)
                {
                    process.kill();
                    temp.deleteFile();
                    error = u ("Cancelado.");
                    return nullptr;
                }
                juce::Thread::sleep (50);
            }
            const auto output = process.readAllProcessOutput().trim();
            if (process.getExitCode() != 0 || ! temp.existsAsFile())
            {
                temp.deleteFile();
                error = u ("FFmpeg no pudo leer el archivo") + (output.isNotEmpty() ? ": " + output.substring (0, 300) : juce::String ("."));
                return nullptr;
            }
            {
                std::unique_ptr<juce::AudioFormatReader> converted { formats.createReaderFor (temp) };
                if (converted != nullptr)
                    track = readWith (*converted, error);
                else
                    error = u ("No se pudo leer el audio convertido.");
            }
            temp.deleteFile();
            if (track == nullptr)
                return nullptr;
        }

        track->file = file;
        track->name = file.getFileNameWithoutExtension();
        track->computePeaks();
        return track;
    }
}
