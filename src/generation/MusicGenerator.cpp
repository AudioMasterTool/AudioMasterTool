#include "generation/MusicGenerator.h"
#include "i18n/I18n.h"

#include "core/LineProcess.h"
#include "dsp/Loudness.h"
#include "dsp/OnsetAlign.h"
#include "studio/AudioClip.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace amt::generation
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        struct TempFolder
        {
            juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                    .getChildFile ("AudioMasterTool-ia-" + juce::Uuid().toString().substring (0, 12));
            ~TempFolder() { folder.deleteRecursively(); }
        };

        juce::String writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio, float gain)
        {
            juce::AudioBuffer<float> scaled (audio);
            scaled.applyGain (gain);
            auto output = std::make_unique<juce::FileOutputStream> (file);
            if (! output->openedOk())
                return u ("No se puede escribir en ") + file.getFullPathName();
            std::unique_ptr<juce::OutputStream> stream = std::move (output);
            juce::WavAudioFormat format;
            const auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (musicRate).withNumChannels (audio.getNumChannels()).withBitsPerSample (24));
            if (writer == nullptr)
                return u ("No se puede escribir en ") + file.getFullPathName();
            return writer->writeFromAudioSampleBuffer (scaled, 0, scaled.getNumSamples()) && writer->flush()
                     ? juce::String() : u ("No se puede escribir en ") + file.getFullPathName();
        }

        /** Lee un WAV en estéreo a 48 kHz. */
        bool readWav (const juce::File& file, juce::AudioBuffer<float>& out)
        {
            auto stream = file.createInputStream();
            if (stream == nullptr)
                return false;
            juce::WavAudioFormat format;
            const std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (stream.release(), true));
            if (reader == nullptr || reader->sampleRate <= 0.0 || reader->numChannels == 0 || reader->lengthInSamples <= 0
                || static_cast<double> (reader->lengthInSamples) / reader->sampleRate > longestMusic + 60.0)
                return false;
            juce::AudioBuffer<float> raw (2, static_cast<int> (reader->lengthInSamples));
            raw.clear();
            if (! reader->read (&raw, 0, raw.getNumSamples(), 0, true, true))
                return false;
            if (reader->numChannels == 1)
                raw.copyFrom (1, 0, raw, 0, 0, raw.getNumSamples());
            out = std::abs (reader->sampleRate - musicRate) < 0.5 ? std::move (raw) : studio::resample (raw, reader->sampleRate, musicRate);
            return true;
        }

        std::vector<float> mono (const juce::AudioBuffer<float>& b)
        {
            std::vector<float> out (static_cast<std::size_t> (b.getNumSamples()), 0.0f);
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                juce::FloatVectorOperations::addWithMultiply (out.data(), b.getReadPointer (ch), 1.0f / static_cast<float> (b.getNumChannels()), b.getNumSamples());
            return out;
        }

        struct Level { double lufs = dsp::LoudnessMeter::silence, peakDb = dsp::LoudnessMeter::silence; };
        Level measure (const juce::AudioBuffer<float>& b)
        {
            dsp::LoudnessMeter meter;
            meter.prepare (musicRate);
            meter.setTruePeakEnabled (false);
            meter.process (b.getReadPointer (0), b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0), b.getNumSamples());
            return { meter.integratedLufs(), meter.samplePeakDb() };
        }

        bool allFinite (const juce::AudioBuffer<float>& b)
        {
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                for (int i = 0; i < b.getNumSamples(); ++i)
                    if (! std::isfinite (b.getSample (ch, i)))
                        return false;
            return true;
        }

        /** El mismo largo que el tramo: lo que sobra se corta y lo que falta es silencio, con un fundido corto al final. */
        juce::AudioBuffer<float> fit (const juce::AudioBuffer<float>& in, int delay, int length)
        {
            juce::AudioBuffer<float> out (2, length);
            out.clear();
            const int from = std::max (0, delay), at = std::max (0, -delay);
            const int n = std::min (in.getNumSamples() - from, length - at);
            if (n > 0)
                for (int ch = 0; ch < 2; ++ch)
                {
                    out.copyFrom (ch, at, in, ch, from, n);
                    const int fade = std::min (n, static_cast<int> (0.005 * musicRate));
                    out.applyGainRamp (ch, at, fade, 0.0f, 1.0f);
                    out.applyGainRamp (ch, at + n - fade, fade, 1.0f, 0.0f);
                }
            return out;
        }

        juce::String explain (const juce::StringArray& log, int code)
        {
            const auto all = log.joinIntoString ("\n");
            for (const auto* sign : { "OutOfDeviceMemory", "OutOfHostMemory", "out of memory", "failed to allocate", "allocation failed", "alloc_buffer" })
                if (all.containsIgnoreCase (sign))
                    return u ("No cabe en la memoria de la tarjeta gráfica: prueba con un tramo más corto o con el modelo normal, y cierra los juegos y programas que la usen.");
            if (all.containsIgnoreCase ("ErrorDeviceLost"))
                return u ("El controlador de la tarjeta gráfica se ha reiniciado a mitad: actualízalo y prueba con un tramo más corto.");
            // STATUS_ILLEGAL_INSTRUCTION: el motor usa instrucciones que este procesador no tiene
            if (static_cast<juce::uint32> (code) == 0xC000001Du)
                return u ("El motor de música no es compatible con el procesador de este equipo (instrucción no admitida).");
            juce::String last;
            for (const auto& line : log)
                if (line.containsIgnoreCase ("failed:") || line.containsIgnoreCase ("error"))
                    last = line;
            if (last.isEmpty() && ! log.isEmpty())
                last = log[log.size() - 1];
            return u ("El motor de música ha fallado (código ") + juce::String (code) + ")" + (last.isNotEmpty() ? ": " + last.substring (0, 300) : juce::String ("."));
        }
    }

    const char* musicModeKey (MusicMode mode) noexcept { return mode == MusicMode::cover ? "cover" : "create"; }

    // =====================================================================================
    std::optional<GpuInfo> bestGpuIn (const juce::String& text)
    {
        // El motor puede escribir avisos antes: el documento es la línea que empieza por «{»
        std::optional<GpuInfo> best;
        for (const auto& line : juce::StringArray::fromLines (text))
        {
            if (! line.trimStart().startsWithChar ('{'))
                continue;
            const auto json = juce::JSON::parse (line);
            const auto* devices = json.getProperty ("devices", {}).getArray();
            if (devices == nullptr)
                continue;
            for (const auto& d : *devices)
            {
                if (d.getProperty ("backend", {}).toString() != "vulkan" || d.getProperty ("type", {}).toString() == "cpu")
                    continue;
                const auto memory = d.getProperty ("memory", {});
                GpuInfo g { static_cast<int> (d.getProperty ("index", 0)), d.getProperty ("description", {}).toString().substring (0, 120),
                            static_cast<juce::int64> (memory.getProperty ("total_bytes", 0)), static_cast<juce::int64> (memory.getProperty ("free_bytes", 0)) };
                // Una integrada dice tener mucha memoria (la del equipo): una de verdad va antes
                const bool integrated = d.getProperty ("type", {}).toString() == "igpu";
                if (integrated)
                    g.totalBytes = std::min<juce::int64> (g.totalBytes, 1);
                if (! best || g.totalBytes > best->totalBytes)
                    best = g;
            }
        }
        return best;
    }

    std::optional<GpuInfo> findGpu (const juce::File& engine, juce::String& error)
    {
        juce::ChildProcess process;
        juce::String output;
        if (process.start (juce::StringArray { engine.getFullPathName(), "--list-devices", "--json" }, juce::ChildProcess::wantStdOut))
        {
            const auto start = juce::Time::getMillisecondCounter();
            runLineProcess (process, [start] { return juce::Time::getMillisecondCounter() - start > 30000; }, [&output] (const juce::String& line) { output << line << "\n"; });
        }
        const auto gpu = bestGpuIn (output);
        if (! gpu)
            error = u ("No se ha encontrado una tarjeta gráfica con Vulkan: hace falta una para hacer música con IA. Si la tienes, actualiza su controlador.");
        return gpu;
    }

    juce::String musicKey (const theory::Key& key)
    {
        static const char* const sharps[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static const char* const flats[] { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        return juce::String ((key.usesFlats() ? flats : sharps)[((key.tonic % 12) + 12) % 12]) + (key.minor ? " minor" : " major");
    }

    juce::AudioBuffer<float> sourceFrom (const juce::AudioBuffer<float>& audio, double sampleRate, double fromSeconds, double seconds)
    {
        const int total = audio.getNumSamples();
        if (sampleRate <= 0.0 || audio.getNumChannels() == 0 || total == 0)
            return {};
        const int from = juce::jlimit (0, total, static_cast<int> (std::llround (std::min (fromSeconds, 1.0e5) * sampleRate)));
        const int count = juce::jlimit (0, total - from, static_cast<int> (std::llround (std::min (seconds, longestMusic) * sampleRate)));
        juce::AudioBuffer<float> part (2, count);
        for (int ch = 0; ch < 2; ++ch)
            part.copyFrom (ch, 0, audio, std::min (ch, audio.getNumChannels() - 1), from, count);
        return count == 0 || std::abs (sampleRate - musicRate) < 0.5 ? part : studio::resample (part, sampleRate, musicRate);
    }

    juce::String checkRequest (const MusicRequest& r)
    {
        if (r.style.trim().isEmpty())
            return u ("Falta describir cómo tiene que sonar.");
        const double seconds = r.mode == MusicMode::cover ? r.source.getNumSamples() / musicRate : r.seconds;
        if (seconds < shortestMusic || seconds > longestMusic)
            return u ("El modelo trabaja con tramos de 10 segundos a 10 minutos; este dura ") + juce::String (seconds, 1) + " s.";
        if (r.mode == MusicMode::cover && measure (r.source).lufs < -60.0)
            return r.sourceName.isNotEmpty() ? u ("El archivo no suena en ese trozo.") : u ("Las pistas elegidas no suenan en ese tramo.");
        return {};
    }

    juce::String requestJson (const MusicRequest& r, const juce::File& source)
    {
        juce::Array<juce::var> list;
        for (std::size_t i = 0; i < r.seeds.size(); ++i)
        {
            auto* o = new juce::DynamicObject();
            const juce::var item (o);
            o->setProperty ("id", "toma-" + juce::String (static_cast<int> (i) + 1));
            o->setProperty ("task_route", r.mode == MusicMode::cover ? "cover" : "text2music");
            o->setProperty ("text", r.style.trim());
            o->setProperty ("lyrics", "[Instrumental]");
            o->setProperty ("seed", static_cast<juce::int64> (r.seeds[i]));
            auto* options = new juce::DynamicObject();
            const juce::var optionsVar (options);
            options->setProperty ("shift", "3.0");              // el de los modelos turbo
            if (r.mode == MusicMode::cover)
            {
                o->setProperty ("audio", source.getFullPathName());
                options->setProperty ("audio_cover_strength", juce::String (juce::jlimit (0.0, 1.0, r.fidelity), 3));
                options->setProperty ("cover_noise_strength", juce::String (juce::jlimit (0.0, 1.0, r.melodyHold), 3));
            }
            else
                options->setProperty ("duration_sec", juce::String (r.seconds, 2));
            if (r.bpm > 0.0)
                options->setProperty ("bpm", juce::String (juce::roundToInt (r.bpm)));
            if (r.key.isNotEmpty())
                options->setProperty ("keyscale", r.key);
            if (r.beatsPerBar > 0)
                options->setProperty ("timesignature", juce::String (r.beatsPerBar));
            o->setProperty ("options", optionsVar);
            list.add (item);
        }
        auto* root = new juce::DynamicObject();
        const juce::var json (root);
        root->setProperty ("requests", list);
        return juce::JSON::toString (json);
    }

    juce::String generateMusic (const MusicInstall& install, const MusicRequest& request, std::vector<MusicTake>& takes,
                                juce::String& warning, const MusicReport& report)
    {
        const auto stage = [&report] (const char* s) { if (report.stage) report.stage (s); };
        const auto progress = [&report] (double p) { return ! report.progress || report.progress (juce::jlimit (0.0, 1.0, p)); };
        if (const auto problem = checkRequest (request); problem.isNotEmpty())
            return problem;
        if (request.seeds.empty() || install.info == nullptr)
            return u ("Falta describir cómo tiene que sonar.");
        stage ("loading");
        juce::String error;
        const auto gpu = findGpu (install.engine, error);
        if (! gpu)
            return error;

        TempFolder temp;
        const auto outputs = temp.folder.getChildFile ("tomas");
        if (! outputs.createDirectory())
            return u ("No se puede crear ") + outputs.getFullPathName();
        const auto input = temp.folder.getChildFile ("fuente.wav"), requests = temp.folder.getChildFile ("peticion.json");
        const bool cover = request.mode == MusicMode::cover;
        const auto sourceLevel = cover ? measure (request.source) : Level {};
        if (cover)
            if (error = writeWav (input, request.source, juce::Decibels::decibelsToGain (static_cast<float> (juce::jmin (60.0, -1.0 - sourceLevel.peakDb)))); error.isNotEmpty())
                return error;
        if (! requests.replaceWithText (requestJson (request, input), false, false, "\n"))
            return u ("No se puede escribir en ") + requests.getFullPathName();

        // Los argumentos van en una lista y la descripción, en el archivo: nada de lo que se escribe pasa por una orden
        const juce::StringArray args { install.engine.getFullPathName(), "--task", "gen", "--family", "ace_step", "--model", install.model.getFullPathName(),
                                       "--backend", "vulkan", "--device", juce::String (gpu->index), "--threads", juce::String (juce::jlimit (2, 16, juce::SystemStats::getNumPhysicalCpus())),
                                       "--session-option", "ace_step.mem_saver=true",
                                       "--request-sequence", requests.getFullPathName(), "--out-dir", outputs.getFullPathName(),
                                       "--out-format", "float32", "--log" };
        juce::ChildProcess process;
        if (! process.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
            return u ("No se pudo arrancar el motor de música: puede que el antivirus lo haya bloqueado.");

        // El motor dice cuándo acaba cada fase; la carga del modelo cuenta como un 15 %
        const auto count = static_cast<double> (request.seeds.size());
        std::atomic<double> reached { 0.01 };
        std::atomic<bool> cancelled { false };
        double finishedTakes = 0.0;
        juce::StringArray log;
        const auto advance = [&] (double part) { reached.store (std::max (reached.load(), 0.15 + 0.8 * std::min (1.0, (finishedTakes + part) / count))); };
        const int code = runLineProcess (process,
            [&] { if (! progress (reached.load())) cancelled.store (true); return cancelled.load(); },
            [&] (const juce::String& line)
            {
                log.add (line);
                if (log.size() > 60)
                    log.remove (0);
                if (line.contains ("ace_step.session.parse_request_ms"))         { stage ("generating"); advance (0.05); }
                else if (line.contains ("ace_step.session.pre_dit_prepare_ms"))    { stage ("generating"); advance (0.2); }
                else if (line.contains ("ace_step.session.diffusion_generate_ms")) advance (0.65);
                else if (line.contains ("ace_step.session.vae_decode_ms"))         advance (0.95);
                else if (line.startsWith ("request_id="))                          { finishedTakes += 1.0; advance (0.0); }
            });
        if (cancelled.load() || code == -2)
            return u ("Cancelado.");

        // Lo que haya terminado, aunque después fallara (la memoria de la tarjeta puede acabarse en la segunda)
        const auto sourceMono = cover ? mono (request.source) : std::vector<float>();
        const int length = cover ? request.source.getNumSamples() : static_cast<int> (std::llround (request.seconds * musicRate));
        for (std::size_t i = 0; i < request.seeds.size(); ++i)
        {
            const auto file = outputs.getChildFile ("toma-" + juce::String (static_cast<int> (i) + 1) + ".wav");
            juce::AudioBuffer<float> audio;
            if (! file.existsAsFile() || ! readWav (file, audio) || ! allFinite (audio))
                continue;
            const auto level = measure (audio);
            // Muda, o tan corta que no es lo que se pidió
            if (level.lufs < -60.0 || audio.getNumSamples() < length * 9 / 10)
                continue;
            MusicTake take;
            take.seed = request.seeds[i];
            int delay = 0;
            if (cover)
            {
                const auto offset = dsp::measureOnsetOffset (sourceMono, mono (audio), musicRate);
                take.confidence = offset.confidence;
                take.offsetMs = offset.seconds * 1000.0;
                take.driftMs = offset.driftSeconds * 1000.0;
                // Menos de 5 ms no se oye; con poco parecido o si se va moviendo, corregir podría empeorarlo
                if (offset.confidence >= 0.25 && std::abs (take.offsetMs) >= 5.0 && std::abs (take.driftMs) < 20.0)
                {
                    delay = static_cast<int> (std::llround (offset.seconds * musicRate));
                    take.aligned = true;
                }
            }
            take.audio = fit (audio, delay, length);
            const double wanted = (cover ? sourceLevel.lufs : -18.0) - level.lufs;
            take.gainDb = std::min (wanted, -1.0 - level.peakDb);       // sin pasar de -1 dBFS
            take.audio.applyGain (juce::Decibels::decibelsToGain (static_cast<float> (take.gainDb)));
            takes.push_back (std::move (take));
        }
        progress (1.0);
        const auto problem = code != 0 ? explain (log, code) : u ("El motor de música ha terminado, pero sin dar un audio que valga.");
        if (takes.empty())
            return problem;
        if (takes.size() < request.seeds.size())
            warning = juce::String (static_cast<int> (takes.size())) + u (" de ") + juce::String (static_cast<int> (request.seeds.size())) + u (" tomas. ") + problem;
        return {};
    }

    // =====================================================================================
    juce::File musicSidecar (const juce::File& audioFile) { return audioFile.withFileExtension (".amtia"); }

    bool isGeneratedTrack (const studio::StudioEngine& engine, int track)
    {
        const auto& clips = engine.getTrack (track).clips;
        return ! clips.empty() && std::all_of (clips.begin(), clips.end(), [&engine] (const auto& c)
        {
            const auto clip = engine.getClip (c.clipId);
            return clip != nullptr && ! clip->isMidi() && musicSidecar (clip->file).existsAsFile();
        });
    }

    std::vector<int> defaultSourceTracks (studio::StudioEngine& engine)
    {
        std::vector<int> out;
        for (int t = 0; t < engine.getNumTracks(); ++t)
            if (const auto& track = engine.getTrack (t); ! track.clips.empty() && ! engine.getControls (t).mute.load() && ! isGeneratedTrack (engine, t))
                out.push_back (t);
        return out;
    }

    juce::String renderSource (studio::StudioEngine& engine, const std::vector<int>& tracks, const studio::StudioEngine::RenderRange& range,
                               juce::AudioBuffer<float>& out, const std::function<bool (double)>& keepGoing)
    {
        if (tracks.empty())
            return u ("No hay ninguna pista que suene para usarla de base.");
        const double rate = engine.getSampleRate();
        const double seconds = rate > 0.0 && range.active() ? static_cast<double> (range.to - range.from) / rate : 0.0;
        if (seconds < shortestMusic || seconds > longestMusic)
            return u ("El modelo trabaja con tramos de 10 segundos a 10 minutos; este dura ") + juce::String (seconds, 1) + " s.";
        TempFolder temp;
        juce::Array<juce::File> files;
        if (const auto error = engine.exportStems (temp.folder, keepGoing, false, &files, { { "fuente", tracks } }, range); error.isNotEmpty())
            return error;
        juce::AudioBuffer<float> audio;
        if (files.size() != 1 || ! readWav (files[0], audio))
            return u ("No se pudo leer el audio de las pistas.");
        out.setSize (2, static_cast<int> (std::llround (seconds * musicRate)));
        out.clear();
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, 0, audio, ch, 0, std::min (audio.getNumSamples(), out.getNumSamples()));
        return {};
    }

    juce::String placeMusic (studio::StudioEngine& engine, const std::vector<MusicTake>& takes, const MusicRequest& request, const MusicModel& model,
                             const juce::String& name, std::int64_t position, const std::vector<int>& sourceTrackIds, bool muteSources,
                             std::vector<PlacedMusic>& placed)
    {
        const double rate = engine.getSampleRate();
        if (rate <= 0.0)
            return u ("No hay dispositivo de audio activo.");
        if (engine.getNumTracks() + static_cast<int> (takes.size()) > studio::StudioEngine::maxTracks)
            return u ("No caben más pistas en el proyecto (el máximo es ") + juce::String (studio::StudioEngine::maxTracks) + ").";
        // Un nombre libre para el grupo: «IA», «IA 2»... Las tomas anteriores no se tocan
        const auto taken = [&engine] (const juce::String& n)
        {
            for (int t = 0; t < engine.getNumTracks(); ++t)
                if (engine.getTrack (t).name.equalsIgnoreCase (n))
                    return true;
            return false;
        };
        const auto wanted = name.trim().isNotEmpty() ? name.trim().substring (0, 40) : juce::String ("IA");
        auto base = wanted;
        for (int n = 2; taken (base); ++n)
            base = wanted + " " + juce::String (n);

        for (std::size_t i = 0; i < takes.size(); ++i)
        {
            const auto& take = takes[i];
            const auto trackName = i == 0 ? base : base + u (" (toma ") + juce::String (static_cast<int> (i) + 1) + ")";
            int index = -1;
            juce::File file;
            const auto audio = std::abs (rate - musicRate) < 0.5 ? take.audio : studio::resample (take.audio, musicRate, rate);
            if (const auto error = engine.placeRenderedClip (index, trackName, audio, position, {}, &file); error.isNotEmpty())
                return error;
            if (i > 0 || (request.mode == MusicMode::cover && ! muteSources))
                engine.getControls (index).mute.store (true);

            auto* o = new juce::DynamicObject();
            const juce::var json (o);
            o->setProperty ("generated_by", "AudioMasterTool");
            o->setProperty ("model", model.name);
            o->setProperty ("model_id", model.id);
            o->setProperty ("model_sha256", model.sha256);
            o->setProperty ("licence", model.licence);
            o->setProperty ("credit", model.credit);
            o->setProperty ("mode", musicModeKey (request.mode));
            o->setProperty ("style", request.style);
            if (request.sourceName.isNotEmpty())
                o->setProperty ("source_file", request.sourceName);
            o->setProperty ("fidelity", request.fidelity);
            o->setProperty ("melody_hold", request.melodyHold);
            o->setProperty ("seed", static_cast<juce::int64> (take.seed));
            o->setProperty ("offset_ms", take.offsetMs);
            o->setProperty ("aligned", take.aligned);
            if (! musicSidecar (file).replaceWithText (juce::JSON::toString (json), false, false, "\n"))
                return u ("No se puede escribir en ") + musicSidecar (file).getFullPathName();
            placed.push_back ({ trackName, index });
        }
        if (muteSources)
            for (const int id : sourceTrackIds)
                if (const int t = engine.trackIndexForId (id); t >= 0)
                    engine.getControls (t).mute.store (true);
        engine.markDirty();
        return {};
    }
}
