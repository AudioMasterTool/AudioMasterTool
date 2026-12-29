#include "ai/ComposeShared.h"

#include "compose/SongCheck.h"
#include "dsp/MixMeter.h"
#include "practice/TrackLoader.h"

#include <algorithm>
#include <cmath>

/** Herramientas para medir la mezcla, compararla con otra canción y revisar lo que está escrito. */
namespace amt::ai::shared
{
    namespace
    {
        using dsp::MixMeter;

        juce::String octaveName (int band)
        {
            const double hz = MixMeter::octaveCentre (band);
            return hz < 40.0 ? juce::String ("31") : juce::String (static_cast<int> (hz));
        }

        juce::var octavesVar (const std::array<double, MixMeter::octaves>& values, int decimals = 1)
        {
            auto o = obj();
            for (int b = 0; b < MixMeter::octaves; ++b)
                o->setProperty (octaveName (b), num (std::max (-100.0, values[static_cast<std::size_t> (b)]), decimals));
            return juce::var (o.get());
        }

        void addMeasures (juce::DynamicObject& o, const MixMeter::Result& r)
        {
            o.setProperty ("lufs", num (r.lufs, 1));
            o.setProperty ("peak_db", num (r.peakDb, 1));
            o.setProperty ("crest_db", num (r.crestDb, 1));
            o.setProperty ("width", num (r.width, 2));
            o.setProperty ("octaves_db", octavesVar (r.octaveDb));
        }

        /** El protagonista si no se dice cuál: la voz o, si no hay, la pista que se llame solista o melodía. */
        int guessLead (const studio::StudioEngine& e, const std::vector<bool>& sounds)
        {
            for (const auto* word : { "voz", "vocal", "vox", "voice", "lead", "solista", "melod" })
                for (int i = 0; i < e.getNumTracks(); ++i)
                    if (sounds[static_cast<std::size_t> (i)] && library::normaliseForSearch (e.getTrack (i).name.toStdString()).find (word) != std::string::npos)
                        return i;
            return -1;
        }

        struct Piece { juce::String name; int bar = 1, bars = 0; std::int64_t from = 0, to = 0; };

        ToolOutcome runMeasure (const RenderSource& source, const std::vector<Piece>& pieces, const std::vector<int>& wanted, int leadTrack,
                                const BackgroundJobs::Reporter& report)
        {
            report.stage ("loading");
            studio::StudioEngine engine;
            juce::StringArray warnings;
            if (const auto error = source.open (engine, warnings); error.isNotEmpty())
                return fail (error);
            report.stage ("rendering");
            const int tracks = engine.getNumTracks();
            const auto fft = std::make_shared<const dsp::Fft> (MixMeter::fftSize);
            const auto rate = engineRate;
            // [sección][pista], y la mezcla (antes del máster) al final
            std::vector<std::vector<std::unique_ptr<MixMeter>>> meters (pieces.size());
            for (auto& list : meters)
                for (int t = 0; t <= tracks; ++t)
                    list.push_back (std::make_unique<MixMeter> (rate, fft));

            std::vector<float> sumLeft, sumRight;
            std::int64_t position = pieces.front().from;
            int pending = 0;                                   // muestras de la mezcla del trozo en marcha
            const auto feed = [&] (int meter, const float* l, const float* r, int n, std::int64_t at)
            {
                for (std::size_t s = 0; s < pieces.size(); ++s)
                {
                    const auto from = std::max (at, pieces[s].from), to = std::min (at + n, pieces[s].to);
                    if (to > from)
                        meters[s][static_cast<std::size_t> (meter)]->process (l + (from - at), r + (from - at), static_cast<int> (to - from));
                }
            };
            const auto flush = [&]
            {
                if (pending > 0)
                    feed (tracks, sumLeft.data(), sumRight.data(), pending, position);
                position += pending;
                pending = 0;
            };
            const auto error = engine.renderTracks ({ pieces.front().from, pieces.back().to }, [&] (int t, const float* l, const float* r, int n)
            {
                if (t == 0)
                {
                    flush();
                    sumLeft.assign (static_cast<std::size_t> (n), 0.0f);
                    sumRight.assign (static_cast<std::size_t> (n), 0.0f);
                    pending = n;
                }
                feed (t, l, r, n, position);
                if (engine.getTrack (t).outputBus == 0)
                    for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
                    {
                        sumLeft[i] += l[i];
                        sumRight[i] += r[i];
                    }
                return true;
            }, report.progress);
            if (error.isNotEmpty())
                return fail (error);
            flush();

            std::vector<std::vector<MixMeter::Result>> results (pieces.size());
            std::vector<bool> sounds (static_cast<std::size_t> (tracks), false);
            for (std::size_t s = 0; s < pieces.size(); ++s)
                for (int t = 0; t <= tracks; ++t)
                {
                    results[s].push_back (meters[s][static_cast<std::size_t> (t)]->finish());
                    if (t < tracks && ! results[s].back().silent())
                        sounds[static_cast<std::size_t> (t)] = true;
                }
            const int lead = leadTrack >= 0 ? leadTrack : guessLead (engine, sounds);

            auto o = obj();
            if (lead >= 0)
                o->setProperty ("lead", engine.getTrack (lead).name);
            juce::Array<juce::var> sections;
            juce::StringArray masked;
            for (std::size_t s = 0; s < pieces.size(); ++s)
            {
                auto section = obj();
                section->setProperty ("section", pieces[s].name);
                section->setProperty ("from_bar", pieces[s].bar);
                section->setProperty ("bars", pieces[s].bars);
                auto mix = obj();
                addMeasures (*mix, results[s].back());
                section->setProperty ("mix", juce::var (mix.get()));
                const auto* main = lead >= 0 && ! results[s][static_cast<std::size_t> (lead)].silent() ? &results[s][static_cast<std::size_t> (lead)] : nullptr;
                juce::Array<juce::var> list, covers;
                for (const int t : wanted)
                {
                    const auto& r = results[s][static_cast<std::size_t> (t)];
                    if (r.silent())
                        continue;
                    auto item = obj();
                    item->setProperty ("track", t + 1);
                    item->setProperty ("name", engine.getTrack (t).name);
                    if (engine.getTrack (t).isBus())
                        item->setProperty ("bus", true);
                    addMeasures (*item, r);
                    if (main != nullptr && t != lead)
                        item->setProperty ("below_lead_lu", num (main->lufs - r.lufs, 1));
                    list.add (juce::var (item.get()));
                }
                // Qué tapa al protagonista: en las octavas donde él tiene su cuerpo, quién suena más fuerte
                if (main != nullptr)
                {
                    const double strongest = *std::max_element (main->octaveDb.begin(), main->octaveDb.end());
                    for (int t = 0; t < tracks; ++t)
                    {
                        const auto& r = results[s][static_cast<std::size_t> (t)];
                        // Los buses repiten lo de sus pistas; y el del propio protagonista no lo tapa
                        if (t == lead || r.silent() || ! engine.getTrack (t).takesClips())
                            continue;
                        for (int b = 0; b < MixMeter::octaves; ++b)
                        {
                            const double own = main->octaveDb[static_cast<std::size_t> (b)], other = r.octaveDb[static_cast<std::size_t> (b)];
                            if (own < strongest - 15.0 || other < own + 1.0)
                                continue;
                            auto item = obj();
                            item->setProperty ("track", t + 1);
                            item->setProperty ("name", engine.getTrack (t).name);
                            item->setProperty ("octave_hz", octaveName (b));
                            item->setProperty ("louder_by_db", num (other - own, 1));
                            covers.add (juce::var (item.get()));
                            masked.addIfNotAlreadyThere (engine.getTrack (t).name);
                        }
                    }
                }
                section->setProperty ("tracks", list);
                if (main != nullptr)
                    section->setProperty ("masking_lead", covers);
                sections.add (juce::var (section.get()));
            }
            o->setProperty ("sections", sections);
            if (lead < 0)
                warnings.add (u ("No se sabe cuál es la pista protagonista: indícala con «lead» para medir la distancia y lo que la tapa."));
            addWarnings (*o, warnings);
            auto summary = juce::String (pieces.size()) + u (" tramos medidos");
            if (lead >= 0)
                summary << u ("; en alguna octava suenan por encima de «") << engine.getTrack (lead).name << u ("»: ")
                        << (masked.isEmpty() ? u ("ninguna") : masked.joinIntoString (", "));
            o->setProperty ("summary", summary);
            return ok (o, summary);
        }
    }

    ToolOutcome measureMixTool (const juce::var& args, const ToolContext& ctx, const Progress& progress)
    {
        juce::String error = unknownArguments (args, { "project", "from_bar", "bars", "tracks", "lead", "by_section", "wait" });
        const auto wait = flag (args, "wait", error);
        const auto bySection = flag (args, "by_section", error);
        if (error.isNotEmpty())
            return fail (error);
        SessionHolder holder (ctx);
        auto p = openProject (holder, ctx, args, false, error);
        if (! p)
            return fail (error);
        if (error = vocalsPending (*p); error.isNotEmpty())
            return fail (error);
        const auto source = renderSource (*p, ctx, error);
        const auto tracks = trackList (p->engine, args, error);
        const auto range = source && error.isEmpty() ? rangeArgs (*p, args, error) : std::nullopt;
        int lead = -1;
        if (error.isEmpty() && args.hasProperty ("lead"))
            lead = trackIndex (p->engine, args, "lead", error);
        if (error.isNotEmpty())
            return fail (error);

        const int lastBar = std::max (1, p->lastBar());
        const int firstWanted = range->active() ? static_cast<int> (std::lround (p->toBar (p->toBeats (range->from)))) : 1;
        const int endWanted = range->active() ? std::min (lastBar + 1, static_cast<int> (std::lround (p->toBar (p->toBeats (range->to))))) : lastBar + 1;
        std::vector<Piece> pieces;
        const auto add = [&] (const juce::String& name, int bar, int end)
        {
            if (end > bar)
                pieces.push_back ({ name, bar, end - bar, p->toSamples (p->barToBeat (bar)), p->toSamples (p->barToBeat (end)) });
        };
        const auto sections = readSongInfo (p->folder).sections;
        if (bySection.value_or (true))
            for (std::size_t i = 0; i < sections.size(); ++i)
                add (sections[i].name, std::max (firstWanted, sections[i].bar), std::min (endWanted, sections[i].bar + barsOf (sections, i, lastBar)));
        if (pieces.empty())
            add (firstWanted == 1 && endWanted == lastBar + 1 ? u ("Toda la canción") : u ("Compases ") + juce::String (firstWanted) + "-" + juce::String (endWanted - 1), firstWanted, endWanted);
        if (pieces.empty())
            return fail (u ("No hay nada que medir en ese tramo."));

        auto request = obj();
        request->setProperty ("project", p->folder.getFullPathName());
        return launch (ctx, wait.value_or (true), request, {},
                       [source = *source, pieces, tracks, lead] (const BackgroundJobs::Reporter& report) { return runMeasure (source, pieces, tracks, lead, report); }, progress, "measure");
    }

    // =====================================================================================
    ToolOutcome compareAudioTool (const juce::var& args, const ToolContext& ctx, const Progress& progress)
    {
        juce::String error = unknownArguments (args, { "path", "reference", "path_from_s", "path_to_s", "reference_from_s", "reference_to_s" });
        struct Side
        {
            juce::File file;
            double from = 0.0, to = 0.0;
            MixMeter::Result measured;
            dsp::LoudnessSummary loudness;
            double seconds = 0.0;
        };
        Side sides[2];
        const char* const keys[2] = { "path", "reference" };
        const char* const fromKeys[2] = { "path_from_s", "reference_from_s" };
        const char* const toKeys[2] = { "path_to_s", "reference_to_s" };
        for (int i = 0; i < 2; ++i)
        {
            const auto path = text (args, keys[i], error);
            sides[i].from = number (args, fromKeys[i], 0.0, 36000.0, error).value_or (0.0);
            sides[i].to = number (args, toKeys[i], 0.0, 36000.0, error).value_or (0.0);
            if (error.isEmpty())
                error = checkInput (ctx, *path, sides[i].file);
            if (error.isNotEmpty())
                return fail (error);
        }
        for (int i = 0; i < 2; ++i)
        {
            auto& side = sides[i];
            const auto part = support::range (progress, 0.5 * i, 0.5 * (i + 1));
            const auto track = practice::loadTrack (side.file, ctx.ffmpegFolder, error, [&part] { return part && ! part (0.0); });
            if (track == nullptr)
                return fail (error.isNotEmpty() ? error : u ("Cancelado."));
            const auto& audio = track->data();
            const auto length = static_cast<std::int64_t> (audio.getNumSamples());
            const auto from = std::clamp<std::int64_t> (std::llround (side.from * track->sampleRate), 0, length);
            const auto to = side.to > 0.0 ? std::clamp<std::int64_t> (std::llround (side.to * track->sampleRate), 0, length) : length;
            if (static_cast<double> (to - from) < track->sampleRate)
                return fail (u ("Hace falta al menos un segundo de «") + side.file.getFileName() + u ("» para compararlo."));
            const float* channels[2] = { audio.getReadPointer (0) + from, audio.getReadPointer (std::min (1, audio.getNumChannels() - 1)) + from };
            side.seconds = static_cast<double> (to - from) / track->sampleRate;
            // Un archivo mono suena por los dos altavoces: se mide así para compararlo con uno estéreo
            const auto loudness = dsp::measureLoudness (channels, 2, static_cast<std::size_t> (to - from), track->sampleRate, support::range (part, 0.2, 0.7));
            if (! loudness)
                return fail (u ("Cancelado."));
            side.loudness = *loudness;
            MixMeter meter (track->sampleRate, nullptr);
            for (std::int64_t at = 0; at < to - from; at += 65536)
            {
                const int n = static_cast<int> (std::min<std::int64_t> (65536, to - from - at));
                meter.process (channels[0] + at, channels[1] + at, n);
                if (part && ! part (0.7 + 0.3 * static_cast<double> (at + n) / static_cast<double> (to - from)))
                    return fail (u ("Cancelado."));
            }
            side.measured = meter.finish();
            if (side.measured.silent())
                return fail (u ("«") + side.file.getFileName() + u ("» está en silencio en ese tramo."));
        }

        auto o = obj();
        const auto describe = [] (const Side& s)
        {
            auto item = obj();
            item->setProperty ("file", s.file.getFileName());
            item->setProperty ("seconds", num (s.seconds, 1));
            item->setProperty ("integrated_lufs", num (s.loudness.integratedLufs, 1));
            item->setProperty ("range_lu", num (s.loudness.rangeLu, 1));
            item->setProperty ("true_peak_dbtp", num (s.loudness.truePeakDb, 1));
            item->setProperty ("peak_to_loudness_db", num (s.loudness.truePeakDb - s.loudness.integratedLufs, 1));
            item->setProperty ("width", num (s.measured.width, 2));
            return juce::var (item.get());
        };
        o->setProperty ("song", describe (sides[0]));
        o->setProperty ("reference", describe (sides[1]));
        // A igual sonoridad: la canción se compara como si se subiera o bajara hasta la de la referencia
        const double gain = sides[1].loudness.integratedLufs - sides[0].loudness.integratedLufs;
        o->setProperty ("gain_to_match_db", num (gain, 1));
        juce::Array<juce::var> bands;
        juce::StringArray notes;
        for (int b = 0; b < MixMeter::octaves; ++b)
        {
            const auto k = static_cast<std::size_t> (b);
            const double mine = std::max (-100.0, sides[0].measured.octaveDb[k] + gain), other = sides[1].measured.octaveDb[k];
            if (mine <= -90.0 && other <= -90.0)
                continue;
            auto item = obj();
            item->setProperty ("octave_hz", octaveName (b));
            item->setProperty ("song_db", num (mine, 1));
            item->setProperty ("reference_db", num (other, 1));
            item->setProperty ("difference_db", num (mine - other, 1));
            item->setProperty ("song_width", num (sides[0].measured.octaveWidth[k], 2));
            item->setProperty ("reference_width", num (sides[1].measured.octaveWidth[k], 2));
            bands.add (juce::var (item.get()));
            if (std::abs (mine - other) >= 3.0 && std::max (mine, other) > -70.0)
                notes.add (octaveName (b) + " Hz " + (mine > other ? "+" : "") + juce::String (mine - other, 1) + " dB");
        }
        o->setProperty ("bands", bands);
        return ok (o, notes.isEmpty() ? u ("A igual sonoridad, ninguna octava se aparta 3 dB o más de la referencia")
                                      : u ("A igual sonoridad, respecto a la referencia: ") + notes.joinIntoString (", "));
    }

    // =====================================================================================
    ToolOutcome checkSongTool (const juce::var& args, const ToolContext& ctx)
    {
        juce::String error = unknownArguments (args, { "project", "from_bar", "bars", "tracks", "key", "limit" });
        const auto fromBar = integer (args, "from_bar", 1, maxBar, error), bars = integer (args, "bars", 1, maxBar, error);
        const auto keyText = text (args, "key", error, false);
        const auto limit = integer (args, "limit", 1, 500, error);
        if (error.isNotEmpty())
            return fail (error);
        if (keyText && ! parseKey (*keyText))
            return fail (u ("No se entiende la tonalidad «") + *keyText + "».");
        SessionHolder holder (ctx);
        auto p = openProject (holder, ctx, args, false, error);
        if (! p)
            return fail (error);
        auto indices = trackList (p->engine, args, error);
        if (error.isNotEmpty())
            return fail (error);
        const auto info = readSongInfo (p->folder);
        const int last = p->lastBar(), first = fromBar.value_or (1);
        const int end = std::min (last, bars ? first + *bars - 1 : last);
        if (end < first)
            return fail (u ("No hay nada escrito en esos compases."));

        compose::CheckOptions options;
        options.firstBar = first;
        options.key = keyText ? parseKey (*keyText) : parseKey (info.key);
        options.maxPerKind = limit.value_or (25);
        for (int bar = first; bar <= end + 1; ++bar)
            options.barStarts.push_back (p->barToBeat (bar));
        for (std::size_t i = 0; i < info.sections.size(); ++i)
        {
            const auto& s = info.sections[i];
            const int from = std::max (first, s.bar), to = std::min (end + 1, s.bar + barsOf (info.sections, i, last));
            if (to > from)
                options.sections.push_back ({ s.name.toStdString(), from, to - from, s.energy });
        }
        std::vector<compose::CheckTrack> tracks;
        std::vector<int> numbers;
        bool audio = false;
        for (const int t : indices)
        {
            const auto& track = p->engine.getTrack (t);
            if (! isMidiTrack (p->engine, t))
            {
                audio = audio || ! track.clips.empty();
                continue;
            }
            if (track.controls->mute.load())
                continue;
            tracks.push_back ({ track.name.toStdString(), p->engine.isDrumTrack (t), soundingNotes (*p, t, options.barStarts.front(), options.barStarts.back()) });
            numbers.push_back (t + 1);
        }
        const auto report = compose::checkSong (tracks, options);

        const auto name = [&] (int i) { return u ("«") + str (tracks[static_cast<std::size_t> (i)].name) + u ("»"); };
        const auto where = [] (const compose::Finding& f)
        {
            return f.bars > 1 ? u ("compases ") + juce::String (f.bar) + "-" + juce::String (f.bar + f.bars - 1) : u ("compás ") + juce::String (f.bar);
        };
        juce::Array<juce::var> findings;
        std::map<juce::String, int> counts;
        for (const auto& f : report.findings)
        {
            using Kind = compose::Finding::Kind;
            juce::String message;
            const auto pitch = [&f] (std::size_t i) { return str (compose::pitchName (f.pitches[i])); };
            switch (f.kind)
            {
                case Kind::clash:
                    message = name (f.tracks[0]) + " " + pitch (0) + u (" choca con ") + name (f.tracks[1]) + " " + pitch (1) + " (" + where (f) + u (", pulso ") + juce::String (f.beat, 2) + u ("; suenan juntas ") + juce::String (f.amount, 2) + u (" pulsos)");
                    break;
                case Kind::outOfKey:
                    message = name (f.tracks[0]) + u (": ") + pitch (0) + u (" no es de la tonalidad y dura ") + juce::String (f.amount, 2) + u (" pulsos (") + where (f) + u (", pulso ") + juce::String (f.beat, 2) + ")";
                    break;
                case Kind::repetition:
                    message = name (f.tracks[0]) + u (" repite lo mismo ") + juce::String (f.bars) + u (" compases seguidos (") + where (f) + ")";
                    break;
                case Kind::gap:
                    message = u ("No suena ninguna nota en ") + where (f);
                    break;
                case Kind::lowRegister:
                    message = name (f.tracks[0]) + u (" y ") + name (f.tracks[1]) + u (" tocan notas distintas a la vez por debajo de C3 (") + where (f) + u ("): el grave se emborrona");
                    break;
                case Kind::mechanical:
                    message = name (f.tracks[0]) + u (" tiene todas las notas en la rejilla y con la misma fuerza: suena a máquina (humanize_notes)");
                    break;
                case Kind::flatDynamics:
                    message = u ("«") + str (f.section) + u ("» tiene más energía apuntada que «") + str (f.other) + u ("», pero no toca más notas ni más fuerte");
                    break;
            }
            ++counts[compose::findingKey (f.kind)];
            auto item = obj();
            item->setProperty ("kind", juce::String (compose::findingKey (f.kind)));
            if (f.bar > 0)
            {
                item->setProperty ("bar", f.bar);
                item->setProperty ("bars", f.bars);
            }
            if (f.beat > 0.0)
                item->setProperty ("beat", num (f.beat, 2));
            juce::Array<juce::var> which;
            for (const int t : f.tracks)
                which.add (numbers[static_cast<std::size_t> (t)]);
            if (! which.isEmpty())
                item->setProperty ("tracks", which);
            item->setProperty ("message", message);
            findings.add (juce::var (item.get()));
        }
        auto o = obj();
        o->setProperty ("findings", findings);
        if (report.omitted > 0)
            o->setProperty ("omitted", report.omitted);
        juce::Array<juce::var> list;
        for (std::size_t i = 0; i < tracks.size(); ++i)
        {
            const auto& s = report.tracks[i];
            if (s.notes == 0)
                continue;
            auto item = obj();
            item->setProperty ("track", numbers[i]);
            item->setProperty ("name", str (tracks[i].name));
            item->setProperty ("notes", s.notes);
            if (! tracks[i].drums)
            {
                item->setProperty ("lowest", str (compose::pitchName (s.lowest)));
                item->setProperty ("median", str (compose::pitchName (s.median)));
                item->setProperty ("highest", str (compose::pitchName (s.highest)));
            }
            item->setProperty ("notes_per_bar", num (s.notesPerBar, 1));
            item->setProperty ("velocity_mean", num (s.velocityMean, 0));
            item->setProperty ("velocity_spread", num (s.velocitySpread, 1));
            item->setProperty ("different_bars", s.distinctBars);
            item->setProperty ("bars_with_notes", s.usedBars);
            list.add (juce::var (item.get()));
        }
        o->setProperty ("tracks", list);
        juce::Array<juce::var> sections;
        for (std::size_t i = 0; i < options.sections.size(); ++i)
        {
            auto item = obj();
            item->setProperty ("section", str (options.sections[i].name));
            item->setProperty ("bar", options.sections[i].bar);
            item->setProperty ("bars", options.sections[i].bars);
            if (options.sections[i].energy)
                item->setProperty ("energy", num (*options.sections[i].energy, 1));
            item->setProperty ("notes_per_bar", num (report.sectionDensity[i], 1));
            item->setProperty ("velocity_mean", num (report.sectionVelocity[i], 0));
            sections.add (juce::var (item.get()));
        }
        if (! sections.isEmpty())
            o->setProperty ("sections", sections);
        juce::StringArray warnings;
        if (! options.key)
            warnings.add (u ("La canción no tiene tonalidad apuntada: no se han buscado notas fuera de ella (set_project con key)."));
        if (audio)
            warnings.add (u ("Las pistas de audio no se revisan: solo las notas escritas."));
        addWarnings (*o, warnings);
        juce::StringArray summary;
        for (const auto& [kind, count] : counts)
            summary.add (kind + " " + juce::String (count));
        return ok (o, findings.isEmpty() ? u ("Nada que señalar en las notas") : juce::String (findings.size()) + u (" avisos: ") + summary.joinIntoString (", "));
    }

    void addMixDefinitions (juce::Array<juce::var>& list)
    {
        const auto project = prop ("string", u ("Ruta completa de la carpeta del proyecto (la de create_project)."));
        const auto tracks = arrayOf (multiType ({ "integer", "string" }, u ("Número o nombre de pista")), u ("Pistas que se enseñan. Por defecto todas."));
        list.add (tool ("measure_mix", u ("Medir la mezcla por pistas"),
                        u ("Mide cada pista dentro de la mezcla (con sus pedales, volumen y panorama, antes del máster) en cada sección de set_sections: sonoridad, pico, cresta, energía por octava, "
                           "anchura (0 mono, 0.5 los dos lados sin relación) y cuánto queda por debajo de la pista protagonista. masking_lead dice qué pistas suenan más fuerte que ella en las "
                           "octavas donde tiene su cuerpo: ahí es donde la tapan. No escribe ningún archivo."),
                        schema ({ { "project", project },
                                  { "from_bar", barProp (u ("Primer compás. Por defecto 1.")) },
                                  { "bars", prop ("integer", u ("Cuántos compases. Por defecto, hasta el final (o lo que dura la sección).")) },
                                  { "tracks", tracks },
                                  { "lead", multiType ({ "integer", "string" }, u ("Pista protagonista. Por defecto, la que se llame voz, lead, solista o melodía.")) },
                                  { "by_section", prop ("boolean", u ("false: todo el tramo junto. Por defecto true.")) },
                                  { "wait", prop ("boolean", u ("false: responde ya con un job para render_status (para canciones largas). Por defecto true.")) } },
                                { "project" }), true, false));
        list.add (tool ("compare_audio", u ("Comparar con una referencia"),
                        u ("Compara dos archivos de audio a igual sonoridad: diferencia en cada octava, anchura, rango de sonoridad y distancia entre pico y sonoridad. "
                           "Para compararla con una canción de referencia, o dos versiones de la misma. Conviene comparar trozos parecidos (estribillo con estribillo)."),
                        schema ({ { "path", prop ("string", u ("Ruta completa de la canción.")) },
                                  { "reference", prop ("string", u ("Ruta completa de la referencia.")) },
                                  { "path_from_s", prop ("number", u ("Segundo donde empieza el trozo de la canción.")) },
                                  { "path_to_s", prop ("number", u ("Segundo donde acaba.")) },
                                  { "reference_from_s", prop ("number", u ("Segundo donde empieza el trozo de la referencia.")) },
                                  { "reference_to_s", prop ("number", u ("Segundo donde acaba.")) } },
                                { "path", "reference" }), true, false));
        list.add (tool ("check_song", u ("Revisar lo que está escrito"),
                        u ("Revisa las notas de todas las pistas sin oírlas: choques de semitono entre pistas, notas largas fuera de la tonalidad, graves que se pisan, partes que se repiten iguales, "
                           "huecos, pistas que suenan a máquina y secciones que deberían crecer y no crecen (con la energía de set_sections). Son avisos para mirar, no errores: un choque puede ser a propósito."),
                        schema ({ { "project", project },
                                  { "from_bar", barProp (u ("Primer compás. Por defecto 1.")) },
                                  { "bars", prop ("integer", u ("Cuántos compases. Por defecto, hasta el final (o lo que dura la sección).")) },
                                  { "tracks", tracks },
                                  { "key", prop ("string", u ("Tonalidad (\"Am\"). Por defecto, la de la canción.")) },
                                  { "limit", prop ("integer", u ("Avisos de cada tipo como mucho. Por defecto 25.")) } },
                                { "project" }), true, false));
    }
}
