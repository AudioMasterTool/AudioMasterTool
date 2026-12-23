#include "ai/AudioTools.h"
#include "ai/ToolSupport.h"
#include "ai/ComposeTools.h"

#include "core/Paths.h"
#include "dsp/Loudness.h"
#include "dsp/Mastering.h"
#include "dsp/SongAnalysis.h"
#include "media/AudioFileWriter.h"
#include "practice/TrackLoader.h"
#include "tags/AudioTags.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace amt::ai
{
    using namespace support;

    namespace
    {
        namespace ms = dsp::mastering;

        std::optional<media::AudioFileFormat> outputFormat (const juce::File& f, int bits, juce::String& error)
        {
            const auto ext = f.getFileExtension().toLowerCase();
            if (ext == ".wav")
                return bits == 16 ? media::AudioFileFormat::wav16 : media::AudioFileFormat::wav24;
            if (ext == ".flac")
                return media::AudioFileFormat::flac;
            if (ext == ".mp3")
                return media::AudioFileFormat::mp3;
            error = u ("El archivo de salida tiene que ser .wav, .flac o .mp3.");
            return std::nullopt;
        }

        // --- Audio ---------------------------------------------------------------------------
        std::unique_ptr<practice::Track> load (const juce::File& file, const ToolContext& ctx, const Progress& progress,
                                               juce::String& error)
        {
            auto track = practice::loadTrack (file, ctx.ffmpegFolder, error, [&progress] { return progress && ! progress (0.0); });
            if (track == nullptr && error.isEmpty())
                error = u ("Cancelado.");
            return track;
        }

        /** Canales para medir o procesar: un archivo mono se carga duplicado y aquí vuelve a ser mono. */
        std::vector<const float*> channelsOf (const practice::Track& t)
        {
            const auto& a = t.data();
            const int used = t.originalChannels == 1 ? 1 : a.getNumChannels();
            std::vector<const float*> ch;
            for (int c = 0; c < used; ++c)
                ch.push_back (a.getReadPointer (c));
            return ch;
        }

        juce::var loudnessObject (double integrated, double rangeLu, double shortTermMax, double truePeak, double samplePeak)
        {
            auto o = obj();
            o->setProperty ("integrated_lufs", num (integrated, 1));
            o->setProperty ("range_lu", num (rangeLu, 1));
            o->setProperty ("max_short_term_lufs", num (shortTermMax, 1));
            o->setProperty ("true_peak_dbtp", num (truePeak, 1));
            o->setProperty ("sample_peak_dbfs", num (samplePeak, 1));
            return juce::var (o.get());
        }

        // --- Etiquetas ----------------------------------------------------------------------
        struct FieldKey { tags::Field field; const char* key; };
        constexpr FieldKey fieldKeys[] = {
            { tags::Field::title, "title" }, { tags::Field::artist, "artist" }, { tags::Field::album, "album" },
            { tags::Field::albumArtist, "album_artist" }, { tags::Field::year, "year" }, { tags::Field::track, "track" },
            { tags::Field::trackTotal, "track_total" }, { tags::Field::disc, "disc" }, { tags::Field::discTotal, "disc_total" },
            { tags::Field::genre, "genre" }, { tags::Field::composer, "composer" }, { tags::Field::bpm, "bpm" },
            { tags::Field::comment, "comment" }, { tags::Field::lyrics, "lyrics" }
        };
        static_assert (std::size (fieldKeys) == static_cast<size_t> (tags::numFields));

        // --- Herramientas -------------------------------------------------------------------
        ToolOutcome audioInfo (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "path" });
            const auto path = text (args, "path", error);
            if (error.isNotEmpty())
                return fail (error);
            juce::File file;
            if (auto e = checkInput (ctx, *path, file); e.isNotEmpty())
                return fail (e);
            auto o = obj();
            o->setProperty ("path", file.getFullPathName());
            o->setProperty ("size_bytes", file.getSize());
            if (tags::isSupported (file))
            {
                const auto info = tags::read (file);
                if (! info.ok)
                    return fail (info.error);
                o->setProperty ("format", info.format);
                o->setProperty ("duration_s", num (info.seconds, 3));
                o->setProperty ("sample_rate", info.sampleRate);
                o->setProperty ("channels", info.channels);
                o->setProperty ("bitrate_kbps", info.bitrateKbps);
                o->setProperty ("has_cover", info.tags.frontCover() != nullptr);
                return ok (o, info.format + ", " + juce::String (info.seconds, 1) + " s, " + juce::String (info.sampleRate) + " Hz");
            }
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            if (reader == nullptr || reader->sampleRate <= 0.0)
                return fail (u ("No se reconoce el formato de «") + file.getFileName() + u ("» (para vídeos y otros formatos usa analyze_audio, que los abre con FFmpeg)."));
            const double seconds = static_cast<double> (reader->lengthInSamples) / reader->sampleRate;
            o->setProperty ("format", reader->getFormatName());
            o->setProperty ("duration_s", num (seconds, 3));
            o->setProperty ("sample_rate", num (reader->sampleRate, 0));
            o->setProperty ("channels", static_cast<int> (reader->numChannels));
            o->setProperty ("bits_per_sample", static_cast<int> (reader->bitsPerSample));
            return ok (o, reader->getFormatName() + ", " + juce::String (seconds, 1) + " s");
        }

        ToolOutcome analyse (const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            juce::String error = unknownArguments (args, { "path", "chord_detail", "include_chords", "include_beats", "note_names", "expected_bpm", "expected_key" });
            const auto path = text (args, "path", error);
            const auto detail = text (args, "chord_detail", error, false);
            const auto withChords = flag (args, "include_chords", error);
            const auto withBeats = flag (args, "include_beats", error);
            const auto naming = text (args, "note_names", error, false);
            const auto expectedBpm = number (args, "expected_bpm", 30.0, 300.0, error);
            const auto expectedKey = text (args, "expected_key", error, false);
            const auto wantedKey = expectedKey ? compose_tools::parseKeyName (*expectedKey) : std::nullopt;
            if (error.isEmpty() && expectedKey && ! wantedKey)
                error = u ("No se entiende la tonalidad «") + *expectedKey + "».";
            if (error.isEmpty() && detail && *detail != "basic" && *detail != "full")
                error = u ("«chord_detail» tiene que ser \"basic\" o \"full\".");
            if (error.isEmpty() && naming && *naming != "english" && *naming != "solfege")
                error = u ("«note_names» tiene que ser \"english\" o \"solfege\".");
            if (error.isNotEmpty())
                return fail (error);
            juce::File file;
            if (auto e = checkInput (ctx, *path, file); e.isNotEmpty())
                return fail (e);
            auto track = load (file, ctx, range (progress, 0.0, 0.2), error);
            if (track == nullptr)
                return fail (error);
            const auto ch = channelsOf (*track);
            dsp::SongAnalysisOptions options;
            options.detail = detail && *detail == "basic" ? dsp::ChordDetail::basic : dsp::ChordDetail::full;
            options.expectedBpm = expectedBpm.value_or (0.0);
            if (wantedKey)
                options.expectedKey = dsp::Key { wantedKey->first, wantedKey->second };
            const auto a = dsp::analyseSong (ch.data(), static_cast<int> (ch.size()), static_cast<std::size_t> (track->data().getNumSamples()),
                                             track->sampleRate, options, range (progress, 0.2, 1.0));
            if (! a.valid)
                return fail (progress && ! progress (1.0) ? u ("Cancelado.") : u ("No se ha podido analizar el audio."));

            const auto names = naming && *naming == "solfege" ? dsp::NoteNaming::Solfege : dsp::NoteNaming::English;
            const bool flats = a.key.key.usesFlats();
            auto keyText = [&] (const dsp::Key& k)
            {
                return juce::String (dsp::pitchClassName (k.tonic, names, k.usesFlats()))
                       + (names == dsp::NoteNaming::Solfege ? (k.minor ? u (" menor") : u (" mayor")) : (k.minor ? " minor" : " major"));
            };
            auto o = obj();
            o->setProperty ("path", file.getFullPathName());
            o->setProperty ("duration_s", num (a.duration, 3));
            o->setProperty ("sample_rate", num (a.sampleRate, 0));
            o->setProperty ("channels", static_cast<int> (ch.size()));
            auto tempo = obj();
            tempo->setProperty ("bpm", a.bpm > 0.0 ? num (a.bpm, 2) : juce::var());
            tempo->setProperty ("confidence", num (a.tempoConfidence, 2));
            tempo->setProperty ("beats_per_bar", a.meter.beatsPerBar);
            tempo->setProperty ("meter_confidence", num (a.meter.confidence, 2));
            tempo->setProperty ("first_downbeat_s", a.beats.empty() ? juce::var()
                                : num (a.beats[std::min (a.beats.size() - 1, static_cast<size_t> (std::max (0, a.meter.downbeat)))], 3));
            juce::Array<juce::var> candidates;
            for (const auto& c : a.tempoCandidates)
            {
                auto item = obj();
                item->setProperty ("bpm", num (c.bpm, 2));
                item->setProperty ("confidence", num (c.confidence, 2));
                candidates.add (juce::var (item.get()));
            }
            tempo->setProperty ("candidates", candidates);
            o->setProperty ("tempo", juce::var (tempo.get()));
            auto key = obj();
            key->setProperty ("name", keyText (a.key.key));
            key->setProperty ("tonic_pitch_class", a.key.key.tonic);
            key->setProperty ("mode", a.key.key.minor ? "minor" : "major");
            key->setProperty ("alternative", keyText (a.key.alternative));
            key->setProperty ("confidence", num (a.key.confidence, 2));
            if (wantedKey)
            {
                key->setProperty ("expected", true);
                key->setProperty ("heard", keyText (a.heardKey.key));
            }
            o->setProperty ("key", juce::var (key.get()));
            auto tuning = obj();
            tuning->setProperty ("cents", num (a.tuningCents, 1));
            tuning->setProperty ("a4_hz", num (a.referenceA4(), 2));
            o->setProperty ("tuning", juce::var (tuning.get()));
            o->setProperty ("loudness", loudnessObject (a.integratedLufs, a.loudnessRangeLu, a.maxShortTermLufs, a.truePeakDb, a.samplePeakDb));

            int chordCount = 0;
            if (withChords.value_or (true))
            {
                constexpr size_t maxChords = 2000;
                juce::Array<juce::var> chords;
                for (const auto& span : a.chords)
                {
                    if (static_cast<size_t> (chords.size()) >= maxChords)
                        break;
                    auto c = obj();
                    c->setProperty ("start_s", num (span.start, 2));
                    c->setProperty ("end_s", num (span.end, 2));
                    c->setProperty ("chord", juce::String (dsp::chordName (span.chord, names, flats)));
                    chords.add (juce::var (c.get()));
                }
                chordCount = chords.size();
                o->setProperty ("chords", chords);
                o->setProperty ("chords_truncated", a.chords.size() > maxChords);
            }
            if (withBeats.value_or (false))
            {
                constexpr size_t maxBeats = 6000;
                juce::Array<juce::var> beats;
                for (size_t i = 0; i < a.beats.size() && i < maxBeats; ++i)
                    beats.add (num (a.beats[i], 3));
                o->setProperty ("beats_s", beats);
                o->setProperty ("beats_truncated", a.beats.size() > maxBeats);
            }
            juce::String summary = (a.bpm > 0.0 ? juce::String (a.bpm, 1) + " BPM, " : u ("sin pulso claro, "))
                                   + keyText (a.key.key) + ", " + juce::String (a.integratedLufs, 1) + " LUFS";
            if (chordCount > 0)
                summary << ", " << chordCount << u (" acordes");
            return ok (o, summary);
        }

        ToolOutcome loudness (const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            juce::String error = unknownArguments (args, { "path" });
            const auto path = text (args, "path", error);
            if (error.isNotEmpty())
                return fail (error);
            juce::File file;
            if (auto e = checkInput (ctx, *path, file); e.isNotEmpty())
                return fail (e);
            auto track = load (file, ctx, range (progress, 0.0, 0.4), error);
            if (track == nullptr)
                return fail (error);
            const auto ch = channelsOf (*track);
            const auto m = dsp::measureLoudness (ch.data(), static_cast<int> (ch.size()), static_cast<std::size_t> (track->data().getNumSamples()),
                                                 track->sampleRate, range (progress, 0.4, 1.0));
            if (! m)
                return fail (u ("Cancelado."));
            auto o = obj();
            o->setProperty ("path", file.getFullPathName());
            o->setProperty ("duration_s", num (track->lengthSeconds(), 3));
            o->setProperty ("channels", static_cast<int> (ch.size()));
            o->setProperty ("loudness", loudnessObject (m->integratedLufs, m->rangeLu, m->maxShortTermLufs, m->truePeakDb, m->samplePeakDb));
            o->setProperty ("max_momentary_lufs", num (m->maxMomentaryLufs, 1));
            return ok (o, juce::String (m->integratedLufs, 1) + " LUFS, pico real " + juce::String (m->truePeakDb, 1) + " dBTP, LRA "
                              + juce::String (m->rangeLu, 1) + " LU");
        }

        ToolOutcome presetsList()
        {
            auto o = obj();
            juce::Array<juce::var> list;
            for (const auto& p : ms::presets())
            {
                auto e = obj();
                e->setProperty ("id", slugify (u (p.name)));
                e->setProperty ("name", u (p.name));
                e->setProperty ("description", u (p.description));
                e->setProperty ("target_lufs", num (p.settings.targetLufs, 1));
                e->setProperty ("ceiling_dbtp", num (p.settings.ceilingDbTp, 1));
                list.add (juce::var (e.get()));
            }
            o->setProperty ("presets", list);
            juce::Array<juce::var> targets;
            for (const auto& t : ms::loudnessTargets())
            {
                auto e = obj();
                e->setProperty ("name", u (t.name));
                e->setProperty ("lufs", num (t.lufs, 1));
                targets.add (juce::var (e.get()));
            }
            o->setProperty ("loudness_targets", targets);
            return ok (o, juce::String (static_cast<int> (ms::presets().size())) + " estilos de masterizado");
        }

        ToolOutcome master (const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            juce::String error = unknownArguments (args, { "input", "output", "preset", "target_lufs", "ceiling_dbtp", "bits", "clip_db", "max_reduction_db", "compression" });
            const auto in = text (args, "input", error);
            const auto outPath = text (args, "output", error);
            const auto preset = text (args, "preset", error, false);
            const auto target = number (args, "target_lufs", -30.0, -5.0, error);
            const auto ceiling = number (args, "ceiling_dbtp", -6.0, 0.0, error);
            const auto clip = number (args, "clip_db", 0.0, 12.0, error);
            const auto maxReduction = number (args, "max_reduction_db", 0.5, 24.0, error);
            const auto compression = number (args, "compression", 0.0, 1.5, error);
            const auto bits = number (args, "bits", 16.0, 24.0, error);
            if (error.isEmpty() && bits && ((std::abs (*bits - 16.0) > 1e-9 && std::abs (*bits - 24.0) > 1e-9)))
                error = u ("«bits» tiene que ser 16 o 24.");
            if (error.isNotEmpty())
                return fail (error);
            const ms::Preset* chosen = nullptr;
            for (const auto& p : ms::presets())
                if (! preset || slugify (u (p.name)) == slugify (*preset))
                {
                    chosen = &p;
                    break;
                }
            if (chosen == nullptr)
                return fail (u ("No existe el estilo «") + *preset + u ("». Usa list_mastering_presets para ver los que hay."));
            juce::File input, output;
            if (auto e = checkInput (ctx, *in, input); e.isNotEmpty())
                return fail (e);
            if (auto e = checkOutput (ctx, *outPath, input, output); e.isNotEmpty())
                return fail (e);
            const auto format = outputFormat (output, bits ? juce::roundToInt (*bits) : 24, error);
            if (! format)
                return fail (error);

            auto track = load (input, ctx, range (progress, 0.0, 0.15), error);
            if (track == nullptr)
                return fail (error);
            auto settings = chosen->settings;
            if (target)
                settings.targetLufs = *target;
            if (ceiling)
                settings.ceilingDbTp = *ceiling;
            if (clip)
                settings.clipDb = *clip;
            if (maxReduction)
                settings.maxReductionDb = *maxReduction;
            if (compression)
            {
                settings.multiband = std::clamp (settings.multiband * *compression, 0.0, 1.0);
                settings.glue = std::clamp (settings.glue * *compression, 0.0, 1.0);
            }
            const auto ch = channelsOf (*track);
            std::vector<std::vector<float>> out;
            ms::Report report;
            if (! ms::process (ch.data(), static_cast<int> (ch.size()), static_cast<std::size_t> (track->data().getNumSamples()),
                               track->sampleRate, settings, nullptr, out, &report, range (progress, 0.15, 0.85)))
                return fail (u ("Cancelado."));
            juce::String notice;
            error = media::writeAudioFile (std::move (out), track->sampleRate, output, *format, range (progress, 0.85, 1.0), &notice,
                                           ctx.ffmpegFolder);
            if (error.isNotEmpty())
                return fail (error);
            auto o = obj();
            o->setProperty ("output", output.existsAsFile() ? output.getFullPathName() : juce::String());
            o->setProperty ("preset", slugify (u (chosen->name)));
            auto level = [] (double lufs, double truePeak, double rangeLu)
            {
                auto l = obj();
                l->setProperty ("integrated_lufs", num (lufs, 1));
                l->setProperty ("true_peak_dbtp", num (truePeak, 1));
                l->setProperty ("range_lu", num (rangeLu, 1));
                return juce::var (l.get());
            };
            o->setProperty ("before", level (report.inLufs, report.inTruePeak, report.inRange));
            o->setProperty ("after", level (report.outLufs, report.outTruePeak, report.outRange));
            o->setProperty ("target_lufs", num (settings.targetLufs, 1));
            o->setProperty ("ceiling_dbtp", num (settings.ceilingDbTp, 1));
            o->setProperty ("gain_db", num (report.gainDb, 1));
            o->setProperty ("limiter_max_reduction_db", num (report.limiterMaxDb, 1));
            o->setProperty ("limiter_average_reduction_db", num (report.limiterAverageDb, 1));
            if (settings.clipDb > 0.0)
            {
                o->setProperty ("clip_max_db", num (report.clipMaxDb, 1));
                o->setProperty ("clipped_percent", num (report.clippedPercent, 2));
            }
            if (settings.maxReductionDb > 0.0)
                o->setProperty ("stopped_by_max_reduction", report.reductionCapped);
            juce::Array<juce::var> warnings;
            for (const auto& w : report.warnings)
                warnings.add (juce::String (w));
            if (notice.isNotEmpty())
                warnings.add (notice);
            o->setProperty ("warnings", warnings);
            return ok (o, u ("Masterizado en «") + output.getFileName() + u ("»: ") + juce::String (report.inLufs, 1) + u (" → ")
                              + juce::String (report.outLufs, 1) + " LUFS");
        }

        ToolOutcome convert (const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            juce::String error = unknownArguments (args, { "input", "output", "bits", "copy_tags" });
            const auto in = text (args, "input", error);
            const auto outPath = text (args, "output", error);
            const auto bits = number (args, "bits", 16.0, 24.0, error);
            const auto copyTags = flag (args, "copy_tags", error);
            if (error.isEmpty() && bits && ((std::abs (*bits - 16.0) > 1e-9 && std::abs (*bits - 24.0) > 1e-9)))
                error = u ("«bits» tiene que ser 16 o 24.");
            if (error.isNotEmpty())
                return fail (error);
            juce::File input, output;
            if (auto e = checkInput (ctx, *in, input); e.isNotEmpty())
                return fail (e);
            if (auto e = checkOutput (ctx, *outPath, input, output); e.isNotEmpty())
                return fail (e);
            const auto format = outputFormat (output, bits ? juce::roundToInt (*bits) : 24, error);
            if (! format)
                return fail (error);
            auto track = load (input, ctx, range (progress, 0.0, 0.5), error);
            if (track == nullptr)
                return fail (error);
            std::vector<std::vector<float>> audio;
            for (const auto* c : channelsOf (*track))
                audio.emplace_back (c, c + track->data().getNumSamples());
            juce::String notice;
            error = media::writeAudioFile (std::move (audio), track->sampleRate, output, *format, range (progress, 0.5, 1.0), &notice,
                                           ctx.ffmpegFolder);
            if (error.isNotEmpty())
                return fail (error);
            auto o = obj();
            o->setProperty ("output", output.existsAsFile() ? output.getFullPathName() : juce::String());
            bool tagsCopied = false;
            juce::Array<juce::var> warnings;
            if (notice.isNotEmpty())
                warnings.add (notice);
            if (copyTags.value_or (true) && output.existsAsFile() && tags::isSupported (input) && tags::isSupported (output))
            {
                const auto e = tags::copy (input, output);
                tagsCopied = e.isEmpty();
                if (e.isNotEmpty())
                    warnings.add (u ("Etiquetas: ") + e);
            }
            o->setProperty ("tags_copied", tagsCopied);
            o->setProperty ("warnings", warnings);
            return ok (o, u ("Convertido a «") + output.getFileName() + u ("»"));
        }

        ToolOutcome readTags (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "path" });
            const auto path = text (args, "path", error);
            if (error.isNotEmpty())
                return fail (error);
            juce::File file;
            if (auto e = checkInput (ctx, *path, file); e.isNotEmpty())
                return fail (e);
            if (! tags::isSupported (file))
                return fail (u ("Ese formato no lleva etiquetas que se puedan leer aquí."));
            const auto info = tags::read (file);
            if (! info.ok)
                return fail (info.error);
            auto t = obj();
            for (const auto& fk : fieldKeys)
                t->setProperty (fk.key, info.tags.get (fk.field));
            auto o = obj();
            o->setProperty ("path", file.getFullPathName());
            o->setProperty ("format", info.format);
            o->setProperty ("tags", juce::var (t.get()));
            if (const auto* cover = info.tags.frontCover())
            {
                auto c = obj();
                c->setProperty ("mime_type", cover->mimeType);
                c->setProperty ("size_bytes", static_cast<juce::int64> (cover->data.getSize()));
                o->setProperty ("cover", juce::var (c.get()));
            }
            o->setProperty ("pictures", static_cast<int> (info.tags.pictures.size()));
            const auto title = info.tags.get (tags::Field::title), artist = info.tags.get (tags::Field::artist);
            return ok (o, (artist.isNotEmpty() ? artist + " - " : juce::String()) + (title.isNotEmpty() ? title : u ("(sin título)")));
        }

        ToolOutcome writeTags (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "path", "tags" });
            const auto path = text (args, "path", error);
            const auto values = args.getProperty ("tags", juce::var());
            if (error.isEmpty() && values.getDynamicObject() == nullptr)
                error = u ("«tags» tiene que ser un objeto, por ejemplo {\"title\": \"...\", \"artist\": \"...\"}.");
            if (error.isNotEmpty())
                return fail (error);
            if (ctx.allowedFolders.isEmpty())
                return fail (u ("La escritura está desactivada: arranca el servidor con --allow <carpeta> para permitirla en esa carpeta."));
            juce::File file;
            if (auto e = checkInput (ctx, *path, file); e.isNotEmpty())
                return fail (e);
            if (! tags::isSupported (file))
                return fail (u ("Ese formato no admite etiquetas."));
            auto info = tags::read (file);
            if (! info.ok)
                return fail (info.error);
            auto newTags = info.tags;
            juce::StringArray changed;
            for (const auto& p : values.getDynamicObject()->getProperties())
            {
                const FieldKey* fk = nullptr;
                for (const auto& k : fieldKeys)
                    if (p.name.toString() == k.key)
                        fk = &k;
                if (fk == nullptr)
                    return fail (u ("Campo desconocido: «") + p.name.toString() + u ("». Campos: title, artist, album, album_artist, year, track, track_total, disc, disc_total, genre, composer, bpm, comment, lyrics."));
                if (! p.value.isString() && ! p.value.isInt() && ! p.value.isInt64() && ! p.value.isDouble())
                    return fail (u ("El valor de «") + p.name.toString() + u ("» tiene que ser un texto o un número."));
                const auto v = p.value.toString();
                if (v.length() > (fk->field == tags::Field::lyrics ? 100000 : 2000))
                    return fail (u ("El valor de «") + p.name.toString() + u ("» es demasiado largo."));
                newTags.set (fk->field, v);
                changed.add (fk->key);
            }
            if (changed.isEmpty())
                return fail (u ("No hay nada que cambiar."));
            if (newTags != info.tags)
                if (auto e = tags::write (file, newTags, false); e.isNotEmpty())
                    return fail (e);
            auto o = obj();
            o->setProperty ("path", file.getFullPathName());
            o->setProperty ("changed", changed);
            return ok (o, u ("Etiquetas guardadas: ") + changed.joinIntoString (", "));
        }

        const char* const toolNames[] = { "audio_info", "analyze_audio", "measure_loudness", "list_mastering_presets",
                                          "master_audio", "convert_audio", "read_tags", "write_tags" };
    }

    juce::String slugify (const juce::String& textIn)
    {
        static const juce::String from = juce::String::fromUTF8 ("áàäâãéèëêíìïîóòöôõúùüûñç");
        static const juce::String to = "aaaaaeeeeiiiiooooouuuunc";
        juce::String out;
        bool dash = false;
        for (auto c : textIn.toLowerCase())
        {
            const int i = from.indexOfChar (c);
            if (i >= 0)
                c = to[i];
            if (juce::CharacterFunctions::isLetterOrDigit (c) && c < 128)
            {
                if (dash && out.isNotEmpty())
                    out << '-';
                out << c;
                dash = false;
            }
            else
            {
                dash = true;
            }
        }
        return out;
    }

    bool isInsideFolders (const juce::File& file, const juce::Array<juce::File>& folders)
    {
        const auto target = resolved (file);
        for (const auto& folder : folders)
        {
            const auto root = resolved (folder);
            if (root == juce::File() || ! root.isDirectory())
                continue;
            if (target == root || target.isAChildOf (root))
                return true;
        }
        return false;
    }

    bool isKnownTool (const juce::String& name)
    {
        for (const auto* n : toolNames)
            if (name == n)
                return true;
        return compose_tools::isKnown (name);
    }

    juce::var toolDefinitions()
    {
        const auto pathProp = prop ("string", u ("Ruta completa del archivo de audio (WAV, FLAC, MP3, Ogg, M4A, vídeos...)."));
        juce::Array<juce::var> list;
        list.add (tool ("audio_info", u ("Información de un archivo de audio"),
                        u ("Formato, duración, frecuencia de muestreo, canales y tasa de bits de un archivo de audio. Rápido: no decodifica el audio."),
                        schema ({ { "path", pathProp } }, { "path" }), true, false));
        list.add (tool ("analyze_audio", u ("Analizar una canción"),
                        u ("Escucha la canción entera y devuelve tempo (BPM), compás, tonalidad, afinación, acordes con sus tiempos y sonoridad "
                           "(EBU R128). Tarda unos segundos por minuto de audio. Las estimaciones pueden fallar en música sin pulso claro "
                           "o muy cromática: 'confidence' indica la seguridad (0..1)."),
                        schema ({ { "path", pathProp },
                                  { "chord_detail", enumProp ({ "basic", "full" }, u ("basic: solo mayores y menores; full (por defecto): también séptimas, sus4 y disminuidos.")) },
                                  { "include_chords", prop ("boolean", u ("Incluir la lista de acordes (por defecto true).")) },
                                  { "include_beats", prop ("boolean", u ("Incluir los tiempos de cada pulso (por defecto false).")) },
                                  { "expected_bpm", prop ("number", u ("Tempo que se espera (30..300): se busca solo cerca de él (±8 %), para que no salga la mitad o el doble. Sin él, candidates da los tempos que mejor encajan.")) },
                                  { "expected_key", prop ("string", u ("Tonalidad que se espera (\"Am\"): los acordes se buscan en ella; heard dice cuál se oye.")) },
                                  { "note_names", enumProp ({ "english", "solfege" }, u ("Nombres de notas: english (C, D, E...; por defecto) o solfege (Do, Re, Mi...).")) } },
                                { "path" }), true, false));
        list.add (tool ("measure_loudness", u ("Medir la sonoridad"),
                        u ("Sonoridad integrada (LUFS), rango de sonoridad (LRA), máximos momentáneo y a corto plazo, pico real (dBTP) y pico de muestra, "
                           "según ITU-R BS.1770-4 / EBU R128. Un archivo mono se mide como mono."),
                        schema ({ { "path", pathProp } }, { "path" }), true, false));
        list.add (tool ("list_mastering_presets", u ("Estilos de masterizado"),
                        u ("Lista los estilos de masterizado (id, descripción, sonoridad y techo) y las sonoridades habituales de las plataformas."),
                        schema ({}, {}), true, false));
        list.add (tool ("master_audio", u ("Masterizar"),
                        u ("Masteriza un archivo y guarda el resultado en un archivo NUEVO (.wav, .flac o .mp3; MP3 necesita FFmpeg). Nunca toca el original "
                           "ni sobrescribe: si el destino existe, usa otro nombre y lo devuelve en 'output'. Necesita que el servidor se haya "
                           "arrancado con --allow <carpeta> y que el destino esté dentro."),
                        schema ({ { "input", prop ("string", u ("Ruta completa del archivo original.")) },
                                  { "output", prop ("string", u ("Ruta completa del archivo nuevo (.wav, .flac o .mp3).")) },
                                  { "preset", prop ("string", u ("id del estilo (list_mastering_presets). Por defecto el primero (transparente).")) },
                                  { "target_lufs", prop ("number", u ("Sonoridad objetivo, de -30 a -5 LUFS (por defecto la del estilo).")) },
                                  { "ceiling_dbtp", prop ("number", u ("Techo de pico real, de -6 a 0 dBTP (por defecto el del estilo).")) },
                                  { "clip_db", prop ("number", u ("Recorte suave antes del limitador (0..12 dB): corta la punta de los golpes sin bajar toda la mezcla. Para másteres fuertes, 3 a 6. Por defecto 0.")) },
                                  { "max_reduction_db", prop ("number", u ("Lo más que puede bajar el limitador (0.5..24 dB). Si para llegar a target_lufs hiciera falta más, se queda más flojo y avisa.")) },
                                  { "compression", prop ("number", u ("Multiplica la compresión del estilo (0 = ninguna, 1 = la suya, hasta 1.5): menos conserva el contraste entre secciones.")) },
                                  { "bits", prop ("integer", u ("16 o 24 bits para WAV (por defecto 24; 16 lleva tramado).")) } },
                                { "input", "output" }), false, false));
        list.add (tool ("convert_audio", u ("Convertir audio"),
                        u ("Convierte un archivo de audio (o el sonido de un vídeo) a WAV, FLAC o MP3 en un archivo NUEVO, copiando etiquetas y carátula. "
                           "No cambia la frecuencia de muestreo. Mismas reglas de seguridad que master_audio."),
                        schema ({ { "input", prop ("string", u ("Ruta completa del archivo original.")) },
                                  { "output", prop ("string", u ("Ruta completa del archivo nuevo (.wav, .flac o .mp3).")) },
                                  { "bits", prop ("integer", u ("16 o 24 bits para WAV (por defecto 24).")) },
                                  { "copy_tags", prop ("boolean", u ("Copiar etiquetas y carátula (por defecto true).")) } },
                                { "input", "output" }), false, false));
        list.add (tool ("read_tags", u ("Leer etiquetas"),
                        u ("Título, artista, álbum, año, pista, género, BPM, letra... de un archivo, y si tiene carátula."),
                        schema ({ { "path", pathProp } }, { "path" }), true, false));
        list.add (tool ("write_tags", u ("Cambiar etiquetas"),
                        u ("Cambia las etiquetas indicadas de un archivo (las demás se conservan; un texto vacío borra el campo). MODIFICA el archivo: "
                           "se escribe en una copia que se comprueba antes de sustituir al original. Solo dentro de las carpetas permitidas."),
                        schema ({ { "path", pathProp },
                                  { "tags", prop ("object", u ("Campos a cambiar: title, artist, album, album_artist, year, track, track_total, disc, disc_total, "
                                                               "genre, composer, bpm, comment, lyrics. Varios artistas o géneros separados por \"; \".")) } },
                                { "path", "tags" }), false, true));
        compose_tools::addDefinitions (list);
        return list;
    }

    ToolOutcome callTool (const juce::String& name, const juce::var& arguments, const ToolContext& context, const Progress& progress)
    {
        const auto args = arguments.isObject() ? arguments : juce::var (new juce::DynamicObject());
        try
        {
            if (name == "audio_info")              return audioInfo (args, context);
            if (name == "analyze_audio")           return analyse (args, context, progress);
            if (name == "measure_loudness")        return loudness (args, context, progress);
            if (name == "list_mastering_presets")  return presetsList();
            if (name == "master_audio")            return master (args, context, progress);
            if (name == "convert_audio")           return convert (args, context, progress);
            if (name == "read_tags")               return readTags (args, context);
            if (name == "write_tags")              return writeTags (args, context);
            if (compose_tools::isKnown (name))     return compose_tools::call (name, args, context, progress);
        }
        catch (const std::bad_alloc&)
        {
            return fail (u ("No hay memoria suficiente para este archivo."));
        }
        catch (const std::exception& e)
        {
            return fail (u ("Error interno: ") + e.what());
        }
        return fail (u ("Herramienta desconocida: ") + name);
    }
}
