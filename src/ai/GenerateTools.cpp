// Música con un modelo de IA que funciona en el equipo: list_music_models y generate_music.
#include "ai/ComposeShared.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <random>

namespace amt::ai::shared
{
    namespace
    {
        juce::var takeVar (const generation::MusicTake& take, bool cover)
        {
            auto o = obj();
            o->setProperty ("seed", static_cast<juce::int64> (take.seed));
            o->setProperty ("gain_db", num (take.gainDb, 1));
            if (cover)
            {
                o->setProperty ("offset_ms", num (take.offsetMs, 1));
                o->setProperty ("offset_corrected", take.aligned);
                o->setProperty ("drift_ms", num (take.driftMs, 1));
                o->setProperty ("rhythm_match", num (take.confidence, 2));
            }
            return juce::var (o.get());
        }
    }

    ToolOutcome listMusicModelsTool (const juce::var& args, const ToolContext& ctx)
    {
        if (const auto error = unknownArguments (args, {}); error.isNotEmpty())
            return fail (error);
        const auto engine = generation::installedEngine (ctx.musicFolder);
        juce::String problem;
        const auto gpu = engine != juce::File() ? generation::findGpu (engine, problem) : std::nullopt;
        const auto install = generation::findInstall ({}, problem, ctx.musicFolder, gpu ? gpu->totalBytes : 0);
        juce::Array<juce::var> list;
        for (const auto& m : generation::musicModels())
        {
            auto v = obj();
            v->setProperty ("id", m.id);
            v->setProperty ("name", m.name);
            v->setProperty ("description", u (m.description));
            v->setProperty ("installed", generation::installedModel (m, ctx.musicFolder) != juce::File());
            v->setProperty ("default", install && install->info == &m);
            v->setProperty ("download_gb", num (static_cast<double> (m.size) / 1.0e9, 1));
            v->setProperty ("recommended_gpu_gb", num (m.memoryGb, 0));
            v->setProperty ("licence", m.licence);
            v->setProperty ("credit", m.credit);
            list.add (juce::var (v.get()));
        }
        auto o = obj();
        o->setProperty ("models", list);
        o->setProperty ("ready", install.has_value() && gpu.has_value());
        if (gpu)
        {
            auto g = obj();
            g->setProperty ("name", gpu->name);
            g->setProperty ("memory_gb", num (static_cast<double> (gpu->totalBytes) / (1024.0 * 1024.0 * 1024.0), 1));
            o->setProperty ("gpu", juce::var (g.get()));
        }
        if (! install || ! gpu)
            o->setProperty ("problem", problem);
        o->setProperty ("notes", u ("Hace música instrumental o cantada, con la letra que se le dé, y funciona en el equipo, sin enviar nada. Se puede publicar y vender. Al subirla a YouTube hay que decir que tiene audio hecho con IA."));
        return ok (o, install && gpu ? juce::String (install->info->name) + u (": listo") : problem);
    }

    void settleMusic (ComposeSession::Impl& session, BackgroundJobs& jobs)
    {
        for (std::size_t i = 0; i < session.music.size();)
        {
            const auto status = jobs.status (session.music[i].job);
            if (status && ! status->finished())
            {
                ++i;
                continue;
            }
            const auto pending = std::move (session.music[i]);
            session.music.erase (session.music.begin() + static_cast<std::ptrdiff_t> (i));
            if (! status || status->state != BackgroundJobs::State::done || pending.takes->empty())
                continue;
            auto* result = status->result.getDynamicObject();       // el que enseña render_status
            const auto before = ComposeSession::Impl::read (pending.folder);
            auto error = session.open (pending.folder);
            std::vector<generation::PlacedMusic> placed;
            if (error.isEmpty() && pending.request.mode == generation::MusicMode::redo)
            {
                const int track = pending.sourceIds.empty() ? -1 : session.engine->trackIndexForId (pending.sourceIds.front());
                error = track < 0 ? u ("La toma ya no existe.") : generation::placeRedo (*session.engine, *pending.takes, pending.request, *pending.model, track, pending.position);
                if (error.isEmpty())        // todas en la misma pista: suena la primera
                    for (std::size_t t = 0; t < pending.takes->size(); ++t)
                        placed.push_back ({ session.engine->getTrack (track).name, track });
            }
            else if (error.isEmpty())
                error = generation::placeMusic (*session.engine, *pending.takes, pending.request, *pending.model, pending.trackName, pending.position,
                                                pending.sourceIds, pending.muteSources, placed);
            if (error.isEmpty())
                error = session.save();
            if (error.isEmpty())
                session.remember (pending.folder, u ("Música con IA en «") + (placed.empty() ? pending.trackName : placed.front().name) + u ("»"), before);
            if (result != nullptr)
            {
                result->setProperty ("placed", error.isEmpty());
                if (error.isEmpty())
                {
                    const auto* takes = result->getProperty ("takes").getArray();
                    for (std::size_t t = 0; takes != nullptr && t < placed.size() && static_cast<int> (t) < takes->size(); ++t)
                        if (auto* take = (*takes)[static_cast<int> (t)].getDynamicObject())
                        {
                            take->setProperty ("track", placed[t].track + 1);
                            take->setProperty ("track_name", placed[t].name);
                            take->setProperty ("mute", session.engine->getControls (placed[t].track).mute.load());
                        }
                }
                else
                    result->setProperty ("error", error);
            }
            if (error.isNotEmpty())
            {
                session.stamp = 0;
                session.notices.add (u ("No se pudo poner la música generada en el proyecto: ") + error);
            }
        }
    }

    juce::String musicPending (const Project& p)
    {
        for (const auto& m : p.session.music)
            if (m.folder == p.folder)
                return u ("Todavía se está generando música para este proyecto (") + m.job + u ("): espera a que termine con render_status, o cancélala con render_cancel.");
        return {};
    }

    ToolOutcome generateMusicTool (const juce::var& args, const ToolContext& ctx, const Progress& progress)
    {
        juce::String error = unknownArguments (args, { "project", "mode", "style", "tracks", "from_bar", "bars", "fidelity", "melody_hold", "takes", "seed",
                                                       "model", "output_track", "mute_sources", "wait", "lyrics", "language" });
        const auto lyrics = text (args, "lyrics", error, false).value_or (juce::String());
        const auto language = text (args, "language", error, false).value_or ("es");
        const auto mode = text (args, "mode", error, false).value_or ("cover");
        const auto style = text (args, "style", error);
        const auto fidelity = number (args, "fidelity", 0.0, 1.0, error);
        const auto melodyHold = number (args, "melody_hold", 0.0, 1.0, error);
        const int takes = integer (args, "takes", 1, 6, error).value_or (3);
        const auto seed = number (args, "seed", 0.0, 4294967295.0, error);
        const auto modelId = text (args, "model", error, false).value_or (juce::String());
        const auto outputTrack = text (args, "output_track", error, false).value_or ("IA");
        const auto muteSources = flag (args, "mute_sources", error);
        const auto wait = flag (args, "wait", error);
        if (error.isNotEmpty())
            return fail (error);
        if (mode != "cover" && mode != "create" && mode != "redo")
            return fail (u ("«mode» es cover, create o redo."));
        if (lyrics.length() > generation::longestLyrics)
            return fail (u ("La letra es demasiado larga: como mucho, ") + juce::String (generation::longestLyrics) + u (" caracteres."));
        const auto& languages = generation::lyricsLanguages();
        if (std::none_of (languages.begin(), languages.end(), [&language] (const auto& l) { return language == l.code; }))
            return fail (u ("«language» es el código de un idioma de la letra: es, en, fr, it, pt, de, ja, ko o zh."));
        if (style->trim().isEmpty() || style->length() > 2000)
            return fail (u ("«style» describe cómo tiene que sonar, con 2000 letras como mucho."));

        SessionHolder holder (ctx);
        auto p = openProject (holder, ctx, args, true, error);
        if (! p)
            return fail (error);
        if (error = vocalsPending (*p); error.isNotEmpty())
            return fail (error);
        const auto install = generation::findInstall (modelId, error, ctx.musicFolder);
        if (! install)
            return fail (error);

        generation::MusicRequest request;
        request.mode = mode == "cover" ? generation::MusicMode::cover : mode == "redo" ? generation::MusicMode::redo : generation::MusicMode::create;
        request.lyrics = lyrics.trim();
        request.language = language;
        const bool cover = request.mode == generation::MusicMode::cover, redo = request.mode == generation::MusicMode::redo;
        request.style = style->trim();
        request.fidelity = fidelity.value_or (0.5);
        request.melodyHold = melodyHold.value_or (0.15);
        std::random_device device;
        for (int i = 0; i < takes; ++i)
            request.seeds.push_back (seed ? static_cast<juce::uint32> (static_cast<std::uint64_t> (*seed) + static_cast<std::uint64_t> (i)) : static_cast<juce::uint32> (device()));

        // El tramo: lo pedido o, sin decir nada, la canción entera
        std::vector<int> tracks, sourceIds;
        std::optional<RenderSource> source;
        studio::StudioEngine::RenderRange range;
        bool wholeSong = false;
        if (cover)
        {
            source = renderSource (*p, ctx, error);
            if (! source)
                return fail (error);
            tracks = args.hasProperty ("tracks") ? trackList (p->engine, args, error) : generation::defaultSourceTracks (p->engine);
            if (error.isNotEmpty())
                return fail (error);
            if (tracks.empty() || std::all_of (tracks.begin(), tracks.end(), [&p] (int t) { return p->engine.getControls (t).mute.load(); }))
                return fail (u ("No hay ninguna pista que suene para usarla de base."));
            for (const int t : tracks)
                sourceIds.push_back (p->engine.getTrack (t).id);
            const auto asked = rangeArgs (*p, args, error);
            if (! asked)
                return fail (error);
            range = asked->active() ? *asked : studio::StudioEngine::RenderRange { 0, p->toSamples (p->barToBeat (p->lastBar() + 1)) };
            wholeSong = range.from == 0 && range.to >= p->toSamples (p->barToBeat (p->lastBar() + 1));
        }
        else if (redo)
        {
            tracks = trackList (p->engine, args, error);
            const auto asked = rangeArgs (*p, args, error);
            if (error.isNotEmpty() || ! asked)
                return fail (error);
            if (tracks.size() != 1 || ! asked->active())
                return fail (u ("Con mode redo hay que decir la pista (una sola, en «tracks») y qué compases se rehacen, con «from_bar» y «bars»."));
            if (muteSources)
                return fail (u ("«tracks» y «mute_sources» solo valen con mode cover."));
            range = *asked;
            const auto& track = p->engine.getTrack (tracks.front());
            const auto under = studio::clipsAt (track.clips, (range.from + range.to) / 2);
            const auto data = under.empty() ? nullptr : p->engine.getClip (track.clips[static_cast<std::size_t> (under.front())].clipId);
            if (data == nullptr)
                return fail (u ("En esos compases de la pista no suena ninguna toma."));
            generation::RedoPlan plan;
            if (error = generation::planRedo (*data, track.clips[static_cast<std::size_t> (under.front())], range.from, range.to, plan); error.isNotEmpty())
                return fail (error);
            range.from = plan.position;
            request.source = std::move (plan.source);
            request.redoFrom = plan.from;
            request.redoTo = plan.to;
            sourceIds.push_back (track.id);
        }
        else
        {
            const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
            const auto bars = integer (args, "bars", 1, maxBar, error);
            if (error.isNotEmpty())
                return fail (error);
            if (! bars)
                return fail (u ("Con mode create hay que decir cuántos compases con «bars»."));
            if (args.hasProperty ("tracks") || muteSources)
                return fail (u ("«tracks» y «mute_sources» solo valen con mode cover."));
            range.from = p->toSamples (p->barToBeat (fromBar.value_or (1)));
            range.to = p->toSamples (p->barToBeat (std::min (maxBar + 1, fromBar.value_or (1) + *bars)));
        }
        const double seconds = static_cast<double> (range.to - range.from) / engineRate;
        if (! redo && (seconds < generation::shortestMusic || seconds > generation::longestMusic))
            return fail (u ("El modelo trabaja con tramos de 10 segundos a 10 minutos; este dura ") + juce::String (seconds, 1) + " s.");
        request.seconds = seconds;
        // Si el tempo cambia dentro del tramo no se le dice ninguno: mandaría uno equivocado
        const double firstBeat = p->toBeats (range.from), lastBeat = p->toBeats (range.to - 1);
        if (std::abs (p->tempoAt (firstBeat) - p->tempoAt (lastBeat)) < 0.01)
            request.bpm = p->tempoAt (firstBeat);
        request.beatsPerBar = p->beatsPerBarAt (firstBeat);
        if (const auto key = parseKey (readSongInfo (p->folder).key))
            request.key = generation::musicKey (*key);
        if (! redo && p->engine.getNumTracks() + takes > studio::StudioEngine::maxTracks)
            return fail (u ("No caben más pistas en el proyecto (el máximo es ") + juce::String (studio::StudioEngine::maxTracks) + ").");

        const bool mute = cover && muteSources.value_or (wholeSong);
        const auto results = std::make_shared<std::vector<generation::MusicTake>>();
        auto work = [install = *install, request, source, tracks, range, results, cover] (const BackgroundJobs::Reporter& report) mutable
        {
            juce::StringArray warnings;
            if (cover)
            {
                report.stage ("rendering");
                studio::StudioEngine engine;
                if (const auto problem = source->open (engine, warnings); problem.isNotEmpty())
                    return fail (problem);
                if (const auto problem = generation::renderSource (engine, tracks, range, request.source, support::range (report.progress, 0.0, 0.1)); problem.isNotEmpty())
                    return fail (problem);
            }
            juce::String warning;
            const generation::MusicReport musicReport { report.stage, support::range (report.progress, cover ? 0.1 : 0.0, 1.0) };
            if (const auto problem = generation::generateMusic (install, request, *results, warning, musicReport); problem.isNotEmpty())
                return fail (problem);
            if (warning.isNotEmpty())
                warnings.add (warning);
            auto o = obj();
            juce::Array<juce::var> list;
            for (const auto& take : *results)
                list.add (takeVar (take, cover));
            o->setProperty ("takes", list);
            o->setProperty ("model", install.info->id);
            o->setProperty ("duration_s", num (results->front().audio.getNumSamples() / generation::musicRate, 2));
            o->setProperty ("credit", install.info->credit);
            addWarnings (*o, warnings);
            return ok (o, juce::String (static_cast<int> (results->size())) + u (" tomas generadas"));
        };

        auto info = obj();
        info->setProperty ("project", p->folder.getFullPathName());
        info->setProperty ("model", install->info->id);
        info->setProperty ("seconds", num (seconds, 1));
        const auto jobs = ctx.jobs != nullptr ? ctx.jobs : std::make_shared<BackgroundJobs>();
        const auto id = jobs->start ("music", juce::var (info.get()), {}, std::move (work));
        if (id.isEmpty())
            return fail (u ("Hay demasiadas exportaciones en la cola: espera a que terminen o cancela alguna con render_cancel."));
        p->session.music.push_back ({ id, p->folder, outputTrack, range.from, sourceIds, mute, request, install->info, results });

        if (! wait.value_or (false) && ctx.jobs != nullptr)
        {
            auto o = juce::DynamicObject::Ptr (jobVar (*jobs->status (id)).getDynamicObject());
            o->setProperty ("next", u ("Se está generando en segundo plano y tarda unos minutos. Pregunta con render_status (admite wait_s) hasta que state sea done: entonces las tomas "
                                       "ya están en sus pistas. Con render_cancel se cancela."));
            o->setProperty ("sources_will_be_muted", mute);
            return ok (o, u ("Generando: ") + id);
        }
        bool stopped = false;
        auto status = jobs->wait (id, -1.0, [&] (double x) { stopped = progress && ! progress (x); return ! stopped; });
        if (stopped)
        {
            jobs->cancel (id);
            status = jobs->wait (id, -1.0);
        }
        settleMusic (p->session, *jobs);
        if (! status || status->state != BackgroundJobs::State::done)
            return fail (status && status->error.isNotEmpty() ? status->error : u ("Cancelado."));
        if (const auto problem = status->result.getProperty ("error", {}).toString(); problem.isNotEmpty())
            return fail (problem);
        return ok (juce::DynamicObject::Ptr (status->result.getDynamicObject()), u ("Música generada"));
    }

    void addGenerateDefinitions (juce::Array<juce::var>& list)
    {
        list.add (tool ("list_music_models", u ("Modelos que hacen música"),
                        u ("Modelos de IA que hacen música en este equipo con generate_music: cuáles están instalados, la tarjeta gráfica, la memoria que piden, la licencia y el crédito. "
                           "Los instala el usuario desde el programa: son varios GB."),
                        schema ({}, {}), true, false));
        list.add (tool ("generate_music", u ("Generar música con IA"),
                        u ("Un modelo de IA vuelve a tocar unas pistas con un sonido más real (mode cover: conserva la melodía, los acordes y el ritmo tanto como diga fidelity) o hace música "
                           "desde cero, instrumental o con letra (mode create), o rehace unos compases de una toma (mode redo). Da varias tomas distintas, cada una en una pista nueva y en su compás, con el desfase medido y corregido y al volumen del original: "
                           "escuchadas por el usuario, se deja la mejor con set_track y se quitan las demás. No toca las notas ni las pistas de origen, salvo silenciarlas con mute_sources. "
                           "Es lento: trabaja en segundo plano y responde con un job para render_status. El resultado depende del azar: prueba con un tramo de 30 a 60 s antes que con la canción entera."),
                        schema ({ { "project", prop ("string", u ("Ruta completa de la carpeta del proyecto (la de create_project).")) },
                                  { "mode", enumProp ({ "cover", "create", "redo" }, u ("cover: a partir de las pistas del proyecto. create: solo con la descripción. redo: rehace unos compases de una toma de audio y deja lo demás igual; las tomas nuevas van encima, en la misma pista, y suena la primera. Por defecto cover.")) },
                                  { "style", prop ("string", u ("Cómo tiene que sonar, en inglés y con detalle: género, tempo, instrumentos, sala, época y carácter. Sin nombres de artistas.")) },
                                  { "lyrics", prop ("string", u ("Letra que canta, con una línea por verso y, si se quiere, [verse], [chorus], [bridge]... entre ellas. Sin letra, es instrumental.")) },
                                  { "language", enumProp ({ "es", "en", "fr", "it", "pt", "de", "ja", "ko", "zh" }, u ("Idioma de la letra. Por defecto es.")) },
                                  { "tracks", arrayOf (multiType ({ "integer", "string" }, u ("Número o nombre.")), u ("Pistas que sirven de base. Por defecto, todas las que suenan (sin lo que ya hizo la IA).")) },
                                  { "from_bar", barProp (u ("Compás donde empieza. Por defecto, la canción entera.")) },
                                  { "bars", prop ("integer", u ("Cuántos compases (de 10 segundos a 10 minutos; con redo, desde 1 segundo). Obligatorio con create y con redo.")) },
                                  { "fidelity", prop ("number", u ("0..1: cuánto sigue al original. Alto: más fiel; bajo: más libre. Por defecto 0.5.")) },
                                  { "melody_hold", prop ("number", u ("0..1: cuánto queda del sonido original al empezar; ayuda a que no pierda la melodía. Por defecto 0.15.")) },
                                  { "takes", prop ("integer", u ("Cuántas tomas (1..6). Por defecto 3.")) },
                                  { "seed", prop ("integer", u ("Semilla de la primera toma, para repetirla. Por defecto, al azar.")) },
                                  { "model", prop ("string", u ("id de list_music_models. Por defecto, el mejor de los instalados.")) },
                                  { "output_track", prop ("string", u ("Nombre de las pistas nuevas. Por defecto «IA».")) },
                                  { "mute_sources", prop ("boolean", u ("Silenciar las pistas de origen y dejar sonando la primera toma. Solo con cover. Por defecto, únicamente si es la canción entera; si no, las tomas nacen en silencio.")) },
                                  { "wait", prop ("boolean", u ("true: no responde hasta terminar (la petición puede caducar). Por defecto false.")) } },
                                { "project", "style" }), false, false));
    }
}
