#include "ai/ComposeShared.h"

#include "core/Paths.h"
#include "library/SampleScan.h"
#include "practice/PracticePlayer.h"

#include <algorithm>
#include <cmath>
#include <set>

/** Herramientas para cambiar lo que ya hay: notas, controladores, tomas de audio, secciones; y para copiar, deshacer y agrupar órdenes. */
namespace amt::ai::shared
{
    // =====================================================================================
    // Notas
    // =====================================================================================
    namespace
    {
        /** Alturas pedidas: un número, un nombre («C4», «kick») o una lista. */
        bool pitchesArg (const juce::var& value, std::set<int>& out, juce::String& error)
        {
            juce::Array<juce::var> items;
            if (const auto* list = value.getArray())
                items = *list;
            else
                items.add (value);
            for (const auto& item : items)
            {
                const auto name = item.toString().trim().toStdString();
                auto note = compose::drumNoteFromName (name);
                if (! note)
                    note = compose::parsePitch (name);
                if (! note)
                {
                    error = u ("Nota o instrumento desconocido: «") + item.toString() + u ("».");
                    return false;
                }
                out.insert (*note);
                if (item.isString() && ! item.toString().containsAnyOf ("0123456789"))
                {
                    if (*note == 36) out.insert (35);       // los dos bombos y las dos cajas de General MIDI
                    if (*note == 38) out.insert (40);
                }
            }
            return true;
        }

        std::optional<int> pitchArg (const juce::var& args, const char* key, juce::String& error)
        {
            if (! args.hasProperty (key))
                return std::nullopt;
            const auto note = compose::parsePitch (args.getProperty (key, {}).toString().toStdString());
            if (! note)
                error = u ("«") + juce::String (key) + u ("» tiene que ser una nota (60, \"C4\").");
            return note;
        }
    }

    ToolOutcome editNotesTool (const juce::var& args, const ToolContext& ctx)
    {
        juce::String error = unknownArguments (args, { "project", "track", "from_bar", "bars", "pitch", "lowest", "highest", "steps", "steps_per_beat",
                                                       "min_velocity", "max_velocity", "delete", "move", "transpose", "set_pitch", "velocity", "velocity_add",
                                                       "velocity_scale", "length", "length_scale" });
        const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
        const auto bars = integer (args, "bars", 1, maxBar, error);
        const auto lowest = pitchArg (args, "lowest", error), highest = pitchArg (args, "highest", error), setPitch = pitchArg (args, "set_pitch", error);
        const auto perBeat = integer (args, "steps_per_beat", 1, 24, error);
        const auto minVelocity = integer (args, "min_velocity", 1, 127, error), maxVelocity = integer (args, "max_velocity", 1, 127, error);
        const bool remove = flag (args, "delete", error).value_or (false);
        const auto move = number (args, "move", -4096.0, 4096.0, error);
        const auto transpose = integer (args, "transpose", -127, 127, error);
        const auto velocity = integer (args, "velocity", 1, 127, error), velocityAdd = integer (args, "velocity_add", -126, 126, error);
        const auto velocityScale = number (args, "velocity_scale", 0.0, 10.0, error);
        const auto length = number (args, "length", 0.01, 256.0, error), lengthScale = number (args, "length_scale", 0.05, 20.0, error);
        std::set<int> pitches, steps;
        if (error.isEmpty() && args.hasProperty ("pitch"))
            pitchesArg (args.getProperty ("pitch", {}), pitches, error);
        if (const auto value = args.getProperty ("steps", {}); error.isEmpty() && ! value.isVoid())
        {
            if (! value.isArray())
                error = u ("«steps» es una lista de casillas del compás contadas desde 1, p. ej. [5, 13].");
            else
                for (const auto& item : *value.getArray())
                    if (const int step = static_cast<int> (item); step >= 1 && step <= 24 * 16)
                        steps.insert (step);
                    else
                        error = u ("«steps» es una lista de casillas del compás contadas desde 1, p. ej. [5, 13].");
        }
        if (error.isNotEmpty())
            return fail (error);
        const bool changes = move || transpose || setPitch || velocity || velocityAdd || velocityScale || length || lengthScale;
        if (remove == changes)
            return fail (remove ? u ("Con «delete» no van más cambios.")
                                : u ("Indica qué hacer con las notas: «delete», «move», «transpose», «set_pitch», «velocity», «velocity_add», «velocity_scale», «length» o «length_scale»."));
        if (transpose && setPitch)
            return fail (u ("Usa «transpose» o «set_pitch», no los dos."));

        SessionHolder holder (ctx);
        auto p = openProject (holder, ctx, args, true, error);
        if (! p)
            return fail (error);
        const int index = trackIndex (p->engine, args, "track", error);
        if (index < 0)
            return fail (error);
        if (! isMidiTrack (p->engine, index))
            return fail (u ("La pista no es MIDI: no tiene notas."));
        if (const auto locked = p->engine.clipsLocked (index); locked.isNotEmpty())
            return fail (locked);

        const auto& map = p->map();
        const int first = fromBar.value_or (1);
        const double from = p->barToBeat (first), to = p->barToBeat (std::min (maxBar + 1, bars ? first + *bars : maxBar + 1));
        const int resolution = perBeat.value_or (4);
        const auto all = soundingNotes (*p, index, 0.0, p->barToBeat (maxBar + 1));
        const auto selected = [&] (const compose::Note& n)
        {
            if (n.start < from - 1.0e-4 || n.start >= to - 1.0e-4)
                return false;
            if ((! pitches.empty() && pitches.count (n.pitch) == 0) || n.pitch < lowest.value_or (0) || n.pitch > highest.value_or (127)
                || n.velocity < minVelocity.value_or (1) || n.velocity > maxVelocity.value_or (127))
                return false;
            if (steps.empty())
                return true;
            // La casilla más cercana: una nota humanizada sigue siendo de la suya
            auto bar = map.positionAtBeat (n.start + 1.0e-4).bar;
            const int count = map.beatsPerBarOfBar (bar) * resolution;
            const int step = static_cast<int> (std::lround ((n.start - map.beatOfBar (bar)) * resolution));
            return steps.count ((step >= count ? 0 : std::max (0, step)) + 1) > 0;
        };

        std::vector<compose::Note> edited;
        double lo = 1.0e9, hi = 0.0;
        int touched = 0, outside = 0;
        const auto cover = [&] (double start, double end)
        {
            lo = std::min (lo, map.beatOfBar (map.positionAtBeat (std::max (0.0, start) + 1.0e-4).bar));
            hi = std::max (hi, map.beatOfBar (map.positionAtBeat (std::max (start, end - 1.0e-3)).bar + 1));
        };
        for (auto n : all)
        {
            if (! selected (n))
            {
                edited.push_back (n);
                continue;
            }
            cover (n.start, n.start + n.length);
            ++touched;
            if (remove)
                continue;
            n.start += move.value_or (0.0);
            n.pitch = setPitch.value_or (n.pitch + transpose.value_or (0));
            if (velocity) n.velocity = *velocity;
            n.velocity = std::clamp (static_cast<int> (std::lround (n.velocity * velocityScale.value_or (1.0))) + velocityAdd.value_or (0), 1, 127);
            const double before = n.length;
            n.length = std::max (0.01, length.value_or (n.length) * lengthScale.value_or (1.0));
            if (lengthScale && ! length)
                for (auto& b : n.bend)
                    b.beat *= n.length / before;
            if (n.start < -1.0e-6 || n.start + n.length > p->barToBeat (maxBar + 1) || n.pitch < 0 || n.pitch > 127)
            {
                ++outside;
                continue;
            }
            n.start = std::max (0.0, n.start);
            cover (n.start, n.start + n.length);
            edited.push_back (n);
        }
        if (touched == 0)
            return fail (u ("Ninguna nota cumple ese filtro (mira read_notes)."));
        if (outside > 0)
            return fail (juce::String (outside) + u (" notas se saldrían de la canción o del teclado (0..127): no se ha cambiado nada."));

        // Dos notas iguales en el mismo sitio se quedan en una: se dice, no se esconde
        growToWholeNotes (*p, all, lo, hi);
        growToWholeNotes (*p, edited, lo, hi);
        std::vector<compose::Note> notes;
        for (auto n : edited)
            if (n.start >= lo - 1.0e-4 && n.start < hi - 1.0e-4)
            {
                n.start = std::max (0.0, n.start - lo);
                notes.push_back (std::move (n));
            }
        WriteResult r;
        const auto wanted = notes.size();
        if (error = writeNotes (*p, index, lo, std::move (notes), hi - lo, false, u ("Editar notas"), r, { true, {} }); error.isNotEmpty())
            return p->discard (error);
        auto o = obj();
        o->setProperty ("track", index + 1);
        o->setProperty (remove ? "notes_removed" : "notes_changed", touched);
        o->setProperty ("notes_left", static_cast<int> (soundingNotes (*p, index, 0.0, p->barToBeat (maxBar + 1)).size()));
        if (const int merged = static_cast<int> (wanted) - r.written; merged > 0)
            o->setProperty ("notes_merged", merged);
        return finish (*p, o, juce::String (touched) + (remove ? u (" notas borradas") : u (" notas cambiadas")));
    }

    // =====================================================================================
    // Controladores
    // =====================================================================================
    namespace
    {
        struct ControllerName { const char* key; int number; };
        constexpr ControllerName controllerNames[] = { { "modulation", 1 }, { "breath", 2 }, { "volume", 7 }, { "pan", 10 }, { "expression", 11 },
                                                       { "sustain", 64 }, { "resonance", 71 }, { "cutoff", 74 } };
    }

    ToolOutcome writeControlsTool (const juce::var& args, const ToolContext& ctx)
    {
        juce::String error = unknownArguments (args, { "project", "track", "controller", "bar", "points", "length_beats" });
        const auto lengthBeats = number (args, "length_beats", 0.25, 40000.0, error);
        const auto* list = args.getProperty ("points", {}).getArray();
        if (error.isEmpty() && (list == nullptr || list->size() > 2000))
            error = u ("«points» es una lista de {\"start\": pulsos, \"value\": 0..127, \"shape\": \"line\" o \"step\"} ([] con «length_beats» borra ese tramo).");
        int controller = -1;
        const auto named = args.getProperty ("controller", {});
        if (named.isInt() || named.isInt64() || named.isDouble())
            controller = static_cast<int> (named);
        for (const auto& c : controllerNames)
            if (named.toString().equalsIgnoreCase (c.key))
                controller = c.number;
        if (error.isEmpty() && (controller < 0 || controller > 119))
            error = u ("«controller» es modulation, breath, volume, pan, expression, sustain, resonance, cutoff o un número de controlador (0..119).");
        if (error.isNotEmpty())
            return fail (error);
        if (list->isEmpty() && ! lengthBeats)
            return fail (u ("Sin puntos hace falta «length_beats»: el tramo en el que se borra ese controlador."));

        SessionHolder holder (ctx);
        auto p = openProject (holder, ctx, args, true, error);
        if (! p)
            return fail (error);
        const int index = trackIndex (p->engine, args, "track", error);
        const auto start = startBeat (*p, args, error);
        if (index < 0 || ! start)
            return fail (error);
        if (! isMidiTrack (p->engine, index))
            return fail (u ("La pista no es MIDI: no tiene controladores."));
        if (const auto locked = p->engine.clipsLocked (index); locked.isNotEmpty())
            return fail (locked);

        std::vector<compose::Control> points;
        for (const auto& item : *list)
        {
            if (! item.isObject())
                return fail (u ("Cada punto es {\"start\": pulsos, \"value\": 0..127}."));
            error = unknownArguments (item, { "start", "bar", "beat", "value", "shape" });
            const auto at = number (item, "start", 0.0, 40000.0, error);
            const auto value = number (item, "value", 0.0, 127.0, error);
            const auto shape = text (item, "shape", error, false);
            const auto absolute = item.hasProperty ("bar") ? startBeat (*p, item, error) : std::optional<double>();
            if (error.isEmpty() && (! value || at.has_value() == absolute.has_value()))
                error = u ("Cada punto necesita «value» y su sitio: «start» (pulsos desde «bar») o «bar» y «beat».");
            if (error.isEmpty() && shape && *shape != "line" && *shape != "step")
                error = u ("«shape» tiene que ser line o step.");
            if (error.isNotEmpty())
                return fail (error);
            points.push_back ({ at ? *start + *at : *absolute, controller, *value, shape.value_or ("line") == "line" });
        }
        std::stable_sort (points.begin(), points.end(), [] (const auto& a, const auto& b) { return a.beat < b.beat; });
        const double from = points.empty() ? *start : std::min (*start, points.front().beat);
        const double to = std::max (from + lengthBeats.value_or (0.0), points.empty() ? from : points.back().beat);
        if (! points.empty())
            points.back().ramp = false;         // después del último se queda ahí

        // Se reescribe de barra a barra, sin cortar notas
        double lo = p->map().beatOfBar (p->map().positionAtBeat (from + 1.0e-4).bar);
        double hi = p->map().beatOfBar (p->map().positionAtBeat (to + 1.0e-4).bar + 1);
        if (p->toBar (hi) > maxBar + 1.0)
            return fail (u ("Se pasa del compás ") + juce::String (maxBar) + ".");
        const auto all = soundingNotes (*p, index, 0.0, p->barToBeat (maxBar + 1));
        growToWholeNotes (*p, all, lo, hi);
        std::vector<compose::Note> notes;
        for (auto n : all)
            if (n.start >= lo - 1.0e-4 && n.start < hi - 1.0e-4)
            {
                n.start = std::max (0.0, n.start - lo);
                notes.push_back (std::move (n));
            }
        ControlChange change;
        for (auto c : soundingControls (*p, index, lo, hi))
            if (c.number == controller && (c.beat + lo < from - 1.0e-6 || c.beat + lo > to + 1.0e-6))
                change.add.push_back (c);
        for (auto c : points)
        {
            c.beat -= lo;
            change.add.push_back (c);
        }
        // Un punto de salida de antes no debe ir en recta hasta los nuevos si estos empiezan de golpe
        std::stable_sort (change.add.begin(), change.add.end(), [] (const auto& a, const auto& b) { return a.beat < b.beat; });
        // El controlador se quita del tramo aunque no queden puntos suyos
        if (change.add.empty())
        {
            const auto entering = soundingControls (*p, index, std::max (0.0, lo - 1.0e-3), lo);
            double value = static_cast<double> (studio::defaultControlValue (controller));
            for (const auto& c : entering)
                if (c.number == controller)
                    value = c.value;
            change.add.push_back ({ 0.0, controller, value, false });
        }
        WriteResult r;
        const auto wanted = notes.size();
        if (error = writeNotes (*p, index, lo, std::move (notes), hi - lo, false, u ("Escribir controladores"), r, change); error.isNotEmpty())
            return p->discard (error);
        if (static_cast<std::size_t> (r.written) != wanted)
            return p->discard (u ("No se ha cambiado nada: se habrían perdido notas."));
        auto o = obj();
        o->setProperty ("track", index + 1);
        o->setProperty ("controller", controller);
        o->setProperty ("points_written", static_cast<int> (points.size()));
        o->setProperty ("from_bar", num (p->toBar (from), 3));
        o->setProperty ("to_bar", num (p->toBar (to), 3));
        const auto kind = p->engine.getTrackInstrumentRef (index).kind;
        if (kind == juce::String (static_cast<int> (library::EntryKind::sfz)) && controller != 64 && controller != 7 && controller != 10 && controller != 11)
            p->session.notices.add (u ("En un SFZ, ese controlador solo se nota si el instrumento lo usa."));
        return finish (*p, o, juce::String (points.size()) + u (" puntos del controlador ") + juce::String (controller));
    }

    // =====================================================================================
    // Tomas de audio
    // =====================================================================================
    juce::String stretchTrackAudio (Project& p, int index, const studio::TempoMap& from, const studio::TempoMap& to)
    {
        for (int i = 0; i < static_cast<int> (p.engine.getTrack (index).clips.size()); ++i)
        {
            const auto placed = p.engine.getTrack (index).clips[static_cast<std::size_t> (i)];
            const auto data = p.engine.getClip (placed.clipId);
            if (data == nullptr || data->isMidi())
                continue;
            const auto place = [&] (std::int64_t sample) { return to.sampleAtBeat (from.beatAt (sample, engineRate), engineRate); };
            auto next = placed;
            next.start = place (placed.start);
            next.length = std::max<std::int64_t> (studio::minClipLength, place (placed.end()) - next.start);
            // Solo cambia de sitio si el tempo de debajo es el mismo
            bool same = std::abs (next.length - placed.length) <= 1;
            for (int k = 1; k < 16 && same; ++k)
                same = std::abs (place (placed.start + placed.length * k / 16) - next.start - placed.length * k / 16) <= 2;
            if (same)
            {
                next.length = placed.length;
                p.engine.setClipEdit (index, i, next, u ("Cambiar tempo"));
                continue;
            }
            if (static_cast<double> (next.length) / engineRate > studio::maxClipMinutes * 60.0)
                return u ("Una toma pasaría de ") + juce::String (studio::maxClipMinutes, 0) + u (" minutos al estirarla.");
            const auto sourceAt = [&] (std::int64_t n)
            {
                const double seconds = from.secondsAtBeat (to.beatAt (next.start + n, engineRate));
                return static_cast<double> (placed.offset) + seconds * engineRate - static_cast<double> (placed.start);
            };
            auto audio = practice::warpAudio (data->audio, engineRate, next.length, sourceAt, 0.0);
            const double ratio = static_cast<double> (next.length) / static_cast<double> (placed.length);
            next.offset = 0;
            next.fadeIn = static_cast<std::int64_t> (static_cast<double> (placed.fadeIn) * ratio);
            next.fadeOut = static_cast<std::int64_t> (static_cast<double> (placed.fadeOut) * ratio);
            if (auto error = p.engine.setClipAudio (index, i, std::move (audio), next, u ("-tempo"), u ("Cambiar tempo")); error.isNotEmpty())
                return error;
        }
        return {};
    }

    ToolOutcome editClipTool (const juce::var& args, const ToolContext& ctx)
    {
        juce::String error = unknownArguments (args, { "project", "track", "clip", "trim_start_s", "trim_end_s", "fade_in_s", "fade_out_s", "gain_db", "reverse",
                                                       "stretch", "stretch_to_bars", "transpose", "move_to_bar", "move_to_beat", "split_bar", "split_beat", "delete" });
        const auto clipNumber = integer (args, "clip", 1, 100000, error);
        constexpr double most = studio::maxClipMinutes * 60.0;
        const auto trimStart = number (args, "trim_start_s", -most, most, error), trimEnd = number (args, "trim_end_s", -most, most, error);
        const auto fadeIn = number (args, "fade_in_s", 0.0, most, error), fadeOut = number (args, "fade_out_s", 0.0, most, error);
        const auto gain = number (args, "gain_db", studio::minClipGainDb, studio::maxClipGainDb, error);
        const bool reverse = flag (args, "reverse", error).value_or (false), remove = flag (args, "delete", error).value_or (false);
        const auto stretch = number (args, "stretch", 0.25, 4.0, error), toBars = number (args, "stretch_to_bars", 0.0625, 1000.0, error);
        const auto semitones = number (args, "transpose", -24.0, 24.0, error);
        const auto moveBar = integer (args, "move_to_bar", 1, maxBar, error), splitBar = integer (args, "split_bar", 1, maxBar, error);
        const auto moveBeat = number (args, "move_to_beat", 1.0, 17.0, error), splitBeat = number (args, "split_beat", 1.0, 17.0, error);
        if (error.isNotEmpty())
            return fail (error);
        const bool edits = trimStart || trimEnd || fadeIn || fadeOut || gain || reverse || stretch || toBars || semitones || moveBar || moveBeat;
        const bool split = splitBar || splitBeat;
        if (static_cast<int> (edits) + static_cast<int> (split) + static_cast<int> (remove) != 1)
            return fail (u ("Indica qué hacer con la toma: recortar, fundir, ganancia, invertir, estirar, transportar o mover (se pueden juntar); o solo dividir; o solo borrar."));
        if (stretch && toBars)
            return fail (u ("Usa «stretch» o «stretch_to_bars», no los dos."));

        SessionHolder holder (ctx);
        auto p = openProject (holder, ctx, args, true, error);
        if (! p)
            return fail (error);
        const int index = trackIndex (p->engine, args, "track", error);
        if (index < 0)
            return fail (error);
        if (isMidiTrack (p->engine, index) || p->engine.getTrack (index).isBus())
            return fail (u ("edit_clip es para las tomas de audio; las notas se cambian con edit_notes."));
        if (const auto locked = p->engine.clipsLocked (index); locked.isNotEmpty())
            return fail (locked);
        // «clip» cuenta como en get_project: las tomas de audio que están cargadas
        std::vector<int> list;
        const auto& clips = p->engine.getTrack (index).clips;
        for (int i = 0; i < static_cast<int> (clips.size()); ++i)
            if (p->engine.getClip (clips[static_cast<std::size_t> (i)].clipId) != nullptr)
                list.push_back (i);
        if (list.empty())
            return fail (u ("Esa pista no tiene ninguna toma."));
        if (! clipNumber && list.size() > 1)
            return fail (u ("La pista tiene ") + juce::String (list.size()) + u (" tomas: indica cuál con «clip» (get_project las numera)."));
        if (clipNumber.value_or (1) > static_cast<int> (list.size()))
            return fail (u ("Esa pista solo tiene ") + juce::String (list.size()) + u (" tomas."));
        const int k = list[static_cast<std::size_t> (clipNumber.value_or (1) - 1)];
        const auto placed = clips[static_cast<std::size_t> (k)];
        const auto data = p->engine.getClip (placed.clipId);

        // Una posición dicha a medias (solo el pulso) se entiende en el compás donde empieza la toma
        const auto position = [&] (const std::optional<int>& bar, const std::optional<double>& beat) -> std::optional<std::int64_t>
        {
            const int inBar = bar.value_or (static_cast<int> (p->map().positionAtBeat (p->toBeats (placed.start) + 1.0e-4).bar));
            if (const int beats = p->map().beatsPerBarOfBar (inBar); beat && *beat >= beats + 1.0)
            {
                error = u ("«beat» va de 1 a ") + juce::String (beats) + u (" (más los decimales).");
                return std::nullopt;
            }
            return p->toSamples (p->barToBeat (inBar, beat.value_or (1.0)));
        };
        auto o = obj();
        o->setProperty ("track", index + 1);
        const auto describe = [&] (const char* key, const studio::PlacedClip& c)
        {
            auto item = obj();
            item->setProperty ("from_bar", num (p->toBar (p->toBeats (c.start)), 3));
            item->setProperty ("bars", num (p->toBar (p->toBeats (c.end())) - p->toBar (p->toBeats (c.start)), 3));
            item->setProperty ("seconds", num (static_cast<double> (c.length) / engineRate, 3));
            item->setProperty ("gain_db", num (c.gainDb, 1));
            o->setProperty (key, juce::var (item.get()));
        };
        if (remove)
        {
            p->engine.deleteClip (index, k);
            o->setProperty ("clips_left", static_cast<int> (list.size()) - 1);
            return finish (*p, o, u ("Toma borrada (su archivo sigue en la carpeta del proyecto)"));
        }
        if (split)
        {
            const auto at = position (splitBar, splitBeat);
            if (! at)
                return fail (error);
            if (! p->engine.splitClip (index, k, *at))
                return fail (u ("Ese punto no cae dentro de la toma."));
            describe ("first", p->engine.getTrack (index).clips[static_cast<std::size_t> (k)]);
            describe ("second", p->engine.getTrack (index).clips[static_cast<std::size_t> (k + 1)]);
            return finish (*p, o, u ("Toma dividida: ahora son la ") + juce::String (clipNumber.value_or (1)) + u (" y la ") + juce::String (clipNumber.value_or (1) + 1));
        }

        // Recorte: positivo quita, negativo recupera lo que se había recortado
        auto next = placed;
        const auto source = p->engine.getClipSourceLength (placed.clipId);
        const auto samples = [] (double seconds) { return static_cast<std::int64_t> (std::llround (seconds * engineRate)); };
        if (trimStart)
        {
            const auto by = std::max (samples (*trimStart), -next.offset);
            next.start += by;
            next.offset += by;
            next.length -= by;
            if (next.start < 0)
                return fail (u ("Al recuperar ese trozo la toma empezaría antes del principio de la canción."));
        }
        if (trimEnd)
            next.length = std::min (next.length - samples (*trimEnd), source - next.offset);
        if (next.length < studio::minClipLength)
            return fail (u ("El recorte se lleva toda la toma: dura ") + juce::String (static_cast<double> (placed.length) / engineRate, 2) + " s.");
        if (moveBar || moveBeat)
        {
            const auto at = position (moveBar, moveBeat);
            if (! at)
                return fail (error);
            next.start = *at;
        }
        if (gain)
            next.gainDb = static_cast<float> (*gain);

        double ratio = stretch.value_or (1.0);
        if (toBars)
        {
            const double startBar = p->toBar (p->toBeats (next.start));
            const auto end = p->toSamples (p->map().beatOfFractionalBar (startBar + *toBars));
            ratio = static_cast<double> (end - next.start) / static_cast<double> (next.length);
            if (ratio < 0.25 || ratio > 4.0)
                return fail (u ("Para eso habría que estirar la toma por ") + juce::String (ratio, 2) + u (": solo se puede entre 0,25 y 4."));
        }
        if (static_cast<double> (next.length) * ratio / engineRate > most)
            return fail (u ("La toma pasaría de ") + juce::String (studio::maxClipMinutes, 0) + u (" minutos."));
        const bool warp = std::abs (ratio - 1.0) > 1.0e-6 || std::abs (semitones.value_or (0.0)) > 1.0e-6;
        if (warp || reverse)
        {
            // Solo lo que suena: lo recortado se queda en el archivo original
            juce::AudioBuffer<float> audio (data->audio.getNumChannels(), static_cast<int> (next.length));
            for (int c = 0; c < audio.getNumChannels(); ++c)
                audio.copyFrom (c, 0, data->audio, c, static_cast<int> (next.offset), static_cast<int> (next.length));
            if (reverse)
            {
                audio.reverse (0, audio.getNumSamples());
                std::swap (next.fadeIn, next.fadeOut);
            }
            if (warp)
            {
                const auto length = std::max<std::int64_t> (studio::minClipLength, std::llround (static_cast<double> (next.length) * ratio));
                audio = practice::warpAudio (audio, engineRate, length, [ratio] (std::int64_t n) { return static_cast<double> (n) / ratio; }, semitones.value_or (0.0));
                next.length = length;
                next.fadeIn = static_cast<std::int64_t> (static_cast<double> (next.fadeIn) * ratio);
                next.fadeOut = static_cast<std::int64_t> (static_cast<double> (next.fadeOut) * ratio);
                o->setProperty ("stretch", num (ratio, 4));
            }
            next.offset = 0;
            if (fadeIn)  next.fadeIn = samples (*fadeIn);
            if (fadeOut) next.fadeOut = samples (*fadeOut);
            if (error = p->engine.setClipAudio (index, k, std::move (audio), next, warp ? u ("-editada") : u ("-al-reves"), u ("Editar toma")); error.isNotEmpty())
                return p->discard (error);
        }
        else
        {
            if (fadeIn)  next.fadeIn = samples (*fadeIn);
            if (fadeOut) next.fadeOut = samples (*fadeOut);
            p->engine.setClipEdit (index, k, next, u ("Editar toma"));
        }
        const auto& now = p->engine.getTrack (index).clips[static_cast<std::size_t> (k)];
        describe ("clip", now);
        if ((fadeIn && std::abs (now.fadeIn - samples (*fadeIn)) > 1) || (fadeOut && std::abs (now.fadeOut - samples (*fadeOut)) > 1))
            p->session.notices.add (u ("Los fundidos no cabían enteros en la toma y se han acortado."));
        return finish (*p, o, u ("Toma cambiada"));
    }

    // =====================================================================================
    // Copiar, deshacer, secciones
    // =====================================================================================
    ToolOutcome duplicateProjectTool (const juce::var& args, const ToolContext& ctx)
    {
        juce::String error = unknownArguments (args, { "project", "to" });
        const auto path = text (args, "to", error);
        if (error.isNotEmpty())
            return fail (error);
        juce::File to;
        if (error = checkProjectFolder (ctx, *path, true, to); error.isNotEmpty())
            return fail (error);
        SessionHolder holder (ctx);
        auto p = openProject (holder, ctx, args, false, error);
        if (! p)
            return fail (error);
        if (to.exists())
            return fail (u ("Ya existe «") + to.getFullPathName() + u ("»: elige un nombre de carpeta nuevo."));
        if (! to.getParentDirectory().isDirectory())
            return fail (u ("No existe la carpeta donde crear el proyecto: ") + to.getParentDirectory().getFullPathName());
        if (to.isAChildOf (p->folder))
            return fail (u ("La copia no puede ir dentro del propio proyecto."));
        // El proyecto y su audio; no las copias de seguridad ni las mezclas exportadas que haya al lado
        bool good = to.createDirectory().wasOk() && p->folder.getChildFile ("project.xml").copyFileTo (to.getChildFile ("project.xml"));
        if (const auto song = p->folder.getChildFile ("cancion.json"); good && song.existsAsFile())
            good = song.copyFileTo (to.getChildFile ("cancion.json"));
        if (const auto audio = p->folder.getChildFile ("Audio"); good && audio.isDirectory())
            good = audio.copyDirectoryTo (to.getChildFile ("Audio"));
        if (! good)
        {
            to.deleteRecursively();                 // la acaba de crear esta orden
            return fail (u ("No se pudo copiar el proyecto (¿queda sitio en el disco?)."));
        }
        auto o = obj();
        o->setProperty ("project", to.getFullPathName());
        o->setProperty ("copied_from", p->folder.getFullPathName());
        return ok (o, u ("Copia en «") + to.getFullPathName() + u ("»: los cambios en una no tocan la otra"));
    }

    ToolOutcome undoTool (const juce::var& args, const ToolContext& ctx)
    {
        juce::String error = unknownArguments (args, { "project", "steps", "redo", "list" });
        const auto steps = integer (args, "steps", 1, static_cast<int> (ComposeSession::Impl::maxHistory), error);
        const bool redo = flag (args, "redo", error).value_or (false), only = flag (args, "list", error).value_or (false);
        const auto path = text (args, "project", error);
        juce::File folder;
        if (error.isEmpty())
            error = checkProjectFolder (ctx, *path, true, folder);
        if (error.isNotEmpty())
            return fail (error);
        if (ctx.compose == nullptr)
            return fail (u ("Deshacer solo existe en el servidor MCP: desde la línea de órdenes cada orden empieza de cero."));
        auto& session = *ctx.compose->impl;
        auto& h = session.history[folder.getFullPathName()];
        const auto describe = [&h] (juce::DynamicObject& o)
        {
            for (const auto& [key, list] : { std::pair ("can_undo", &h.undo), std::pair ("can_redo", &h.redo) })
            {
                juce::Array<juce::var> names;
                for (auto it = list->rbegin(); it != list->rend() && names.size() < 10; ++it)
                    names.add (it->description);
                o.setProperty (key, names);
            }
        };
        auto o = obj();
        if (only)
        {
            describe (*o);
            return ok (o, juce::String (h.undo.size()) + u (" cambios que se pueden deshacer"));
        }
        auto& from = redo ? h.redo : h.undo;
        auto& other = redo ? h.undo : h.redo;
        if (from.empty())
            return fail (redo ? u ("No hay nada que rehacer.") : u ("No hay nada que deshacer: solo se guardan los cambios hechos en esta sesión del servidor."));
        if (steps.value_or (1) > static_cast<int> (from.size()))
            return fail (u ("Solo hay ") + juce::String (from.size()) + (redo ? u (" cambios que rehacer.") : u (" cambios que deshacer.")));
        if (ComposeSession::Impl::read (folder) != (redo ? from.back().before : from.back().after))
            return fail (u ("El proyecto ha cambiado por otro lado (el programa, otra IA) desde el último cambio de esta sesión: deshacer borraría eso. "
                            "En su carpeta «Copias de seguridad» están las versiones anteriores."));
        juce::Array<juce::var> done;
        for (int i = 0; i < steps.value_or (1); ++i)
        {
            auto step = std::move (from.back());
            from.pop_back();
            if (error = session.write (folder, redo ? step.after : step.before); error.isNotEmpty())
            {
                from.push_back (std::move (step));
                return fail (error);
            }
            done.add (step.description);
            other.push_back (std::move (step));
        }
        o->setProperty (redo ? "redone" : "undone", done);
        describe (*o);
        return ok (o, (redo ? u ("Rehecho: ") : u ("Deshecho: ")) + done[0].toString() + (done.size() > 1 ? u (" y ") + juce::String (done.size() - 1) + u (" más") : juce::String()));
    }

    ToolOutcome setSectionsTool (const juce::var& args, const ToolContext& ctx)
    {
        juce::String error = unknownArguments (args, { "project", "sections" });
        const auto* list = args.getProperty ("sections", {}).getArray();
        if (error.isEmpty() && (list == nullptr || list->size() > 200))
            error = u ("«sections» es una lista de {\"name\": \"Estribillo\", \"bar\": 17, \"bars\": 8, \"energy\": 8} ([] las quita).");
        std::vector<Section> sections;
        for (int i = 0; error.isEmpty() && i < list->size(); ++i)
        {
            const auto& item = list->getReference (i);
            if (! item.isObject())
            {
                error = u ("Cada sección es {\"name\": \"Estribillo\", \"bar\": 17}.");
                break;
            }
            error = unknownArguments (item, { "name", "bar", "bars", "energy" });
            const auto name = text (item, "name", error);
            const auto bar = integer (item, "bar", 1, maxBar, error), bars = integer (item, "bars", 1, maxBar, error);
            const auto energy = number (item, "energy", 0.0, 10.0, error);
            if (error.isEmpty() && (! bar || name->trim().isEmpty() || name->trim().containsOnly ("0123456789")))
                error = u ("Cada sección necesita «name» (que no sea solo un número) y «bar».");
            if (error.isEmpty())
                sections.push_back ({ name->trim().substring (0, 60), *bar, bars.value_or (0), energy });
        }
        std::stable_sort (sections.begin(), sections.end(), [] (const auto& a, const auto& b) { return a.bar < b.bar; });
        for (std::size_t i = 1; i < sections.size() && error.isEmpty(); ++i)
        {
            if (sections[i].bar == sections[i - 1].bar)
                error = u ("Dos secciones empiezan en el compás ") + juce::String (sections[i].bar) + ".";
            else if (sections[i - 1].bars > 0 && sections[i - 1].bar + sections[i - 1].bars > sections[i].bar)
                error = u ("«") + sections[i - 1].name + u ("» se mete en «") + sections[i].name + u ("»: revisa «bars».");
        }
        if (error.isNotEmpty())
            return fail (error);
        SessionHolder holder (ctx);
        auto p = openProject (holder, ctx, args, true, error);
        if (! p)
            return fail (error);
        auto info = readSongInfo (p->folder);
        // Los marcadores que pusieron las secciones de antes se cambian; los demás no se tocan
        const auto at = [&p] (const Section& s) { return p->toSamples (p->barToBeat (s.bar)); };
        for (const auto& old : info.sections)
        {
            const auto& markers = p->engine.getMarkers();
            for (int i = static_cast<int> (markers.size()); --i >= 0;)
                if (markers[static_cast<std::size_t> (i)].name == old.name && std::abs (markers[static_cast<std::size_t> (i)].position - at (old)) <= 2)
                {
                    p->engine.removeMarker (i);
                    break;
                }
        }
        for (const auto& s : sections)
            p->engine.addMarker (at (s), s.name);
        info.sections = sections;
        if (error = writeSongInfo (p->folder, info); error.isNotEmpty())
            return p->discard (error);
        auto o = obj();
        o->setProperty ("sections", sectionsVar (sections, std::max (1, p->lastBar())));
        return finish (*p, o, juce::String (sections.size()) + u (" secciones (también como marcadores en el programa)"));
    }

    // =====================================================================================
    // Biblioteca
    // =====================================================================================
    ToolOutcome scanLibraryTool (const juce::var& args, const ToolContext& ctx)
    {
        juce::String error = unknownArguments (args, { "folder" });
        const auto path = text (args, "folder", error, false);
        if (error.isNotEmpty())
            return fail (error);
        if (ctx.libraryFile == juce::File())
            return fail (u ("No se sabe dónde está la biblioteca del programa."));
        juce::File added;
        if (path)
        {
            if (! isFullPath (*path))
                return fail (u ("Usa la ruta completa de la carpeta: «") + *path + u ("»."));
            added = juce::File (*path);
            if (ctx.allowedFolders.isEmpty() || ! isInsideFolders (added, ctx.allowedFolders))
                return fail (u ("Solo se pueden añadir a la biblioteca carpetas permitidas.") + allowedFoldersHint (ctx));
            if (! added.isDirectory())
                return fail (u ("No existe la carpeta: ") + added.getFullPathName());
        }
        auto xml = ctx.libraryFile.existsAsFile() ? juce::XmlDocument::parse (ctx.libraryFile) : nullptr;
        if (xml == nullptr || ! xml->hasTagName ("AMTLIBRARY"))
        {
            if (ctx.libraryFile.existsAsFile() && ctx.libraryFile.getSize() > 0)
                return fail (u ("No se pudo leer la biblioteca del programa: ábrelo y vuelve a buscar desde allí."));
            xml = std::make_unique<juce::XmlElement> ("AMTLIBRARY");
            xml->setAttribute ("version", 2);
        }
        auto* folderList = xml->getChildByName ("FOLDERS");
        if (folderList == nullptr)
            folderList = xml->createNewChildElement ("FOLDERS");
        juce::Array<juce::File> known;
        for (auto* e : folderList->getChildWithTagNameIterator ("FOLDER"))
            if (juce::File::isAbsolutePath (e->getStringAttribute ("path")))
                known.addIfNotAlreadyThere (juce::File (e->getStringAttribute ("path")));
        if (added != juce::File() && std::none_of (known.begin(), known.end(), [&added] (const juce::File& f) { return f == added || added.isAChildOf (f); }))
            folderList->createNewChildElement ("FOLDER")->setAttribute ("path", added.getFullPathName());

        const auto look = added != juce::File() ? juce::Array<juce::File> { added } : known;
        if (look.isEmpty())
            return fail (u ("La biblioteca no tiene carpetas: indica una con «folder»."));
        juce::Array<juce::File> present;
        juce::StringArray missing;
        for (const auto& f : look)
        {
            if (f.isDirectory())
                present.add (f);
            else
                missing.add (f.getFullPathName());
        }
        const auto scan = library::scanSamples (present, [] (const juce::String&) { return true; });

        // Lo de las carpetas buscadas se cambia por lo que hay; el resto (discos sin conectar incluidos) se queda
        auto* samples = xml->getChildByName ("SAMPLES");
        if (samples == nullptr)
            samples = xml->createNewChildElement ("SAMPLES");
        std::set<juce::String> before;
        for (int i = samples->getNumChildElements(); --i >= 0;)
        {
            auto* e = samples->getChildElement (i);
            const auto location = e->getStringAttribute ("location");
            if (! juce::File::isAbsolutePath (location))
                continue;
            const juce::File file (location);
            if (std::any_of (present.begin(), present.end(), [&file] (const juce::File& f) { return file.isAChildOf (f); }))
            {
                before.insert (location);
                samples->removeChildElement (e, true);
            }
        }
        int fresh = 0;
        juce::Array<juce::var> names;
        for (const auto& entry : scan.entries)
        {
            const auto location = str (entry.location);
            auto* x = samples->createNewChildElement ("ENTRY");
            x->setAttribute ("kind", entry.kind == library::EntryKind::sf2 ? "sf2" : "sfz");
            x->setAttribute ("name", str (entry.name));
            x->setAttribute ("location", location);
            x->setAttribute ("vendor", str (entry.vendor));
            if (before.erase (location) == 0)
            {
                ++fresh;
                if (names.size() < 50)
                    names.add (str (entry.name));
            }
        }
        ctx.libraryFile.getParentDirectory().createDirectory();
        juce::TemporaryFile temp (ctx.libraryFile);
        if (! xml->writeTo (temp.getFile()) || ! temp.overwriteTargetFileWithTemporary())
            return fail (u ("No se pudo guardar ") + ctx.libraryFile.getFullPathName());
        auto o = obj();
        o->setProperty ("found", static_cast<int> (scan.entries.size()));
        o->setProperty ("new", fresh);
        o->setProperty ("removed", static_cast<int> (before.size()));
        if (scan.innerParts > 0)
            o->setProperty ("inner_parts_hidden", scan.innerParts);
        o->setProperty ("new_instruments", names);
        juce::StringArray warnings;
        for (const auto& m : missing)
            warnings.add (u ("No está la carpeta (¿disco sin conectar?): ") + m);
        addWarnings (*o, warnings);
        return ok (o, juce::String (scan.entries.size()) + u (" instrumentos, ") + juce::String (fresh) + u (" nuevos"));
    }

    // =====================================================================================
    // Varias órdenes en una
    // =====================================================================================
    ToolOutcome batchTool (const juce::var& args, const ToolContext& given, const Progress& progress)
    {
        juce::String error = unknownArguments (args, { "project", "steps" });
        const auto path = text (args, "project", error);
        const auto* list = args.getProperty ("steps", {}).getArray();
        if (error.isEmpty() && (list == nullptr || list->isEmpty() || list->size() > 200))
            error = u ("«steps» es una lista (hasta 200) de {\"tool\": \"set_track\", \"args\": {\"track\": 1, \"volume_db\": -8}}.");
        juce::File folder;
        if (error.isEmpty())
            error = checkProjectFolder (given, *path, true, folder);
        if (error.isNotEmpty())
            return fail (error);
        if (! folder.getChildFile ("project.xml").existsAsFile())
            return fail (u ("No hay ningún proyecto en «") + folder.getFullPathName() + u ("» (créalo con create_project)."));

        // Se mira todo antes de tocar nada
        std::vector<std::pair<juce::String, juce::var>> steps;
        for (int i = 0; i < list->size(); ++i)
        {
            const auto& item = list->getReference (i);
            const auto where = u ("Paso ") + juce::String (i + 1) + ": ";
            if (error = item.isObject() ? unknownArguments (item, { "tool", "args" }) : u ("cada paso es {\"tool\": ..., \"args\": {...}}."); error.isNotEmpty())
                return fail (where + error);
            const auto name = item.getProperty ("tool", {}).toString();
            if (! compose_tools::canBatch (name))
                return fail (where + u ("«") + name + u ("» no se puede usar en un batch: solo las que cambian el proyecto."));
            auto stepArgs = item.hasProperty ("args") ? item.getProperty ("args", {}).clone() : juce::var (obj().get());
            if (! stepArgs.isObject())
                return fail (where + u ("«args» tiene que ser un objeto."));
            if (const auto other = stepArgs.getProperty ("project", {}).toString(); other.isNotEmpty() && juce::File::isAbsolutePath (other) && juce::File (other) != folder)
                return fail (where + u ("todos los pasos van en el mismo proyecto."));
            stepArgs.getDynamicObject()->setProperty ("project", folder.getFullPathName());
            steps.emplace_back (name, stepArgs);
        }

        ToolContext ctx = given;
        if (ctx.compose == nullptr)
            ctx.compose = std::make_shared<ComposeSession>();
        auto& session = *ctx.compose->impl;
        const auto before = ComposeSession::Impl::read (folder);
        const auto audio = folder.getChildFile ("Audio");
        const auto files = audio.findChildFiles (juce::File::findFiles, false);
        const bool held = session.holdSaves;
        session.holdSaves = true;
        juce::Array<juce::var> results;
        juce::StringArray summaries;
        ToolOutcome failed;
        for (std::size_t i = 0; i < steps.size(); ++i)
        {
            auto outcome = compose_tools::call (steps[i].first, steps[i].second, ctx, {});
            if (progress && ! progress (static_cast<double> (i + 1) / static_cast<double> (steps.size())))
                outcome = fail (u ("Cancelado."));
            if (outcome.isError)
            {
                failed = std::move (outcome);
                error = u ("Paso ") + juce::String (static_cast<int> (i) + 1) + " (" + steps[i].first + "): " + failed.text + u (" No se ha hecho ninguno.");
                break;
            }
            results.add (outcome.data);
            summaries.add (outcome.text);
        }
        session.holdSaves = held;
        if (error.isEmpty() && ! held)
        {
            SessionHolder holder (ctx);
            if (auto p = openProject (holder, ctx, args, true, error))
                error = p->session.save();
        }
        if (error.isNotEmpty())
        {
            if (const auto restored = session.write (folder, before); restored.isNotEmpty())
                error << " " << restored;
            for (const auto& file : audio.findChildFiles (juce::File::findFiles, false))
                if (! files.contains (file))
                    file.deleteFile();              // solo los que acaba de crear este batch
            return fail (error);
        }
        auto o = obj();
        o->setProperty ("steps_done", results.size());
        o->setProperty ("results", results);
        return ok (o, juce::String (results.size()) + u (" pasos: ") + summaries.joinIntoString ("; "));
    }

    // =====================================================================================
    // Esquemas
    // =====================================================================================
    juce::var barProp (const juce::String& description)
    {
        return multiType ({ "integer", "string" }, description + u (" Vale también el nombre de una sección (\"Estribillo 2\")."));
    }

    void addEditDefinitions (juce::Array<juce::var>& list)
    {
        const auto project = prop ("string", u ("Ruta completa de la carpeta del proyecto (la de create_project)."));
        const auto track = multiType ({ "integer", "string" }, u ("Pista: su número (desde 1, como en get_project) o su nombre."));
        const auto note = [] (const juce::String& what) { return multiType ({ "integer", "string" }, what); };

        list.add (tool ("edit_notes", u ("Cambiar notas escritas"),
                        u ("Borra, mueve, transporta o cambia la fuerza o la duración de las notas que cumplan un filtro, sin reescribir el resto. Los filtros se suman "
                           "(altura, casilla del compás, fuerza, compases); sin ninguno, todas las de esos compases. No corta ninguna nota y deja los controladores como están. "
                           "Ejemplos: quitar el bombo del pulso 3: pitch \"kick\", steps [9], delete true; bajar la melodía una octava en el estribillo: from_bar \"Estribillo\", transpose -12."),
                        schema ({ { "project", project }, { "track", track },
                                  { "from_bar", barProp (u ("Primer compás. Por defecto 1.")) },
                                  { "bars", prop ("integer", u ("Cuántos compases. Por defecto, hasta el final (o lo que dura la sección).")) },
                                  { "pitch", multiType ({ "integer", "string", "array" }, u ("Solo estas notas: 60, \"C4\", un instrumento de batería (\"kick\") o una lista.")) },
                                  { "lowest", note (u ("Solo desde esta nota hacia arriba.")) },
                                  { "highest", note (u ("Solo hasta esta nota.")) },
                                  { "steps", arrayOf (prop ("integer", u ("Casilla desde 1.")), u ("Solo las que empiezan en estas casillas del compás (con 4 por pulso, un 4/4 tiene 16).")) },
                                  { "steps_per_beat", prop ("integer", u ("Casillas por pulso (1..24). Por defecto 4.")) },
                                  { "min_velocity", prop ("integer", u ("Solo las de esta fuerza o más.")) },
                                  { "max_velocity", prop ("integer", u ("Solo las de esta fuerza o menos.")) },
                                  { "delete", prop ("boolean", u ("Borrarlas.")) },
                                  { "move", prop ("number", u ("Moverlas tantos pulsos (negativo, antes).")) },
                                  { "transpose", prop ("integer", u ("Subirlas o bajarlas tantos semitonos.")) },
                                  { "set_pitch", note (u ("Pasarlas todas a esta nota.")) },
                                  { "velocity", prop ("integer", u ("Fuerza nueva (1..127).")) },
                                  { "velocity_add", prop ("integer", u ("Sumar o restar fuerza.")) },
                                  { "velocity_scale", prop ("number", u ("Multiplicar la fuerza.")) },
                                  { "length", prop ("number", u ("Duración nueva en pulsos.")) },
                                  { "length_scale", prop ("number", u ("Multiplicar la duración.")) } },
                                { "project", "track" }), false, true));
        list.add (tool ("write_controls", u ("Escribir controladores MIDI"),
                        u ("Modulación, expresión, pedal y demás controladores en una pista MIDI: crescendos dentro de una nota larga (expression), vibrato con la rueda (modulation), "
                           "pedal de sostenido (sustain 127 y 0). Sustituye los puntos de ese controlador entre el primero y el último; las notas y los demás controladores no cambian."),
                        schema ({ { "project", project }, { "track", track },
                                  { "controller", multiType ({ "string", "integer" }, u ("modulation (1), breath (2), volume (7), pan (10), expression (11), sustain (64), resonance (71), cutoff (74) o el número.")) },
                                  { "bar", barProp (u ("Compás desde el que se cuentan los «start». Por defecto 1.")) },
                                  { "points", arrayOf (objectProp (u ("{\"start\": pulsos (o \"bar\" y \"beat\"), \"value\": 0..127, \"shape\": \"line\" (recta hasta el siguiente, por defecto) | \"step\"}")),
                                                       u ("Puntos. [] con length_beats los borra.")) },
                                  { "length_beats", prop ("number", u ("Largo del tramo que se sustituye, en pulsos. Por defecto, hasta el último punto.")) } },
                                { "project", "track", "controller", "points" }), false, false));
        list.add (tool ("edit_clip", u ("Editar una toma de audio"),
                        u ("Recorta, funde, cambia el volumen, invierte, estira (sin cambiar el tono), transporta (sin cambiar la duración), mueve, divide o borra una toma de audio. "
                           "Varios cambios se pueden pedir juntos; se hacen en este orden: recortar, invertir, estirar y transportar, fundir. El archivo original no se toca."),
                        schema ({ { "project", project }, { "track", track },
                                  { "clip", prop ("integer", u ("Qué toma de la pista, como las numera get_project. No hace falta si solo hay una.")) },
                                  { "trim_start_s", prop ("number", u ("Segundos que se quitan del principio (negativo: recupera lo recortado).")) },
                                  { "trim_end_s", prop ("number", u ("Segundos que se quitan del final (negativo: recupera lo recortado).")) },
                                  { "fade_in_s", prop ("number", u ("Fundido de entrada, en segundos (0 lo quita).")) },
                                  { "fade_out_s", prop ("number", u ("Fundido de salida, en segundos (0 lo quita).")) },
                                  { "gain_db", prop ("number", u ("Volumen de la toma (-24..12 dB).")) },
                                  { "reverse", prop ("boolean", u ("Darle la vuelta.")) },
                                  { "stretch", prop ("number", u ("Duración nueva respecto a la de ahora (0.25..4): 2 = el doble de larga.")) },
                                  { "stretch_to_bars", prop ("number", u ("Estirarla para que dure estos compases (admite decimales).")) },
                                  { "transpose", prop ("number", u ("Semitonos (-24..24, admite decimales).")) },
                                  { "move_to_bar", prop ("integer", u ("Moverla a este compás.")) },
                                  { "move_to_beat", prop ("number", u ("Pulso dentro de ese compás (desde 1).")) },
                                  { "split_bar", prop ("integer", u ("Dividirla en este compás.")) },
                                  { "split_beat", prop ("number", u ("Pulso dentro de ese compás (desde 1).")) },
                                  { "delete", prop ("boolean", u ("Quitarla de la pista.")) } },
                                { "project", "track" }), false, true));
        list.add (tool ("set_sections", u ("Poner nombre a las secciones"),
                        u ("Las secciones de la canción (intro, estrofa, estribillo...) con su compás y su energía de 0 a 10. Sustituye a las que hubiera. Después se puede escribir "
                           "su nombre donde se piden compases: from_bar \"Estribillo 2\" es la segunda sección que se llama Estribillo. En el programa salen como marcadores."),
                        schema ({ { "project", project },
                                  { "sections", arrayOf (objectProp (u ("{\"name\": \"Estribillo\", \"bar\": 17, \"bars\": 8, \"energy\": 8}. Sin bars, hasta la siguiente.")), u ("Las secciones, en cualquier orden.")) } },
                                { "project", "sections" }), false, false));
        list.add (tool ("duplicate_project", u ("Copiar un proyecto"),
                        u ("Copia el proyecto con su audio en una carpeta nueva, para probar otra versión sin tocar esta."),
                        schema ({ { "project", project }, { "to", prop ("string", u ("Ruta completa de la carpeta nueva (dentro de una carpeta permitida).")) } }, { "project", "to" }), false, false));
        list.add (tool ("undo", u ("Deshacer"),
                        u ("Deshace (o rehace) los últimos cambios hechos en este proyecto con estas herramientas durante esta sesión. Si el proyecto ha cambiado por otro lado, no lo toca y avisa."),
                        schema ({ { "project", project },
                                  { "steps", prop ("integer", u ("Cuántos cambios. Por defecto 1.")) },
                                  { "redo", prop ("boolean", u ("Rehacer en vez de deshacer.")) },
                                  { "list", prop ("boolean", u ("Solo enseñar qué se puede deshacer y rehacer.")) } },
                                { "project" }), false, true));
        list.add (tool ("batch", u ("Varias órdenes a la vez"),
                        u ("Hace varias órdenes seguidas en un proyecto y guarda una sola vez: todas o ninguna. Si un paso falla, no se hace ninguno y la respuesta dice cuál. "
                           "Se deshace entero con un undo. Valen todas las que cambian el proyecto (add_track, set_track, write_*, copy_bars, edit_notes...)."),
                        schema ({ { "project", project },
                                  { "steps", arrayOf (objectProp (u ("{\"tool\": \"set_track\", \"args\": {\"track\": 1, \"volume_db\": -8}} (sin project)")), u ("Los pasos, en orden (hasta 200).")) } },
                                { "project", "steps" }), false, true));
        list.add (tool ("scan_library", u ("Buscar instrumentos nuevos"),
                        u ("Vuelve a buscar SFZ y SoundFont en las carpetas de la biblioteca del programa, o añade una carpeta permitida. Para usar un solo archivo no hace falta: "
                           "instrument admite {\"source\":\"library\",\"path\":\"ruta completa\"} si está en una carpeta permitida."),
                        schema ({ { "folder", prop ("string", u ("Ruta completa de una carpeta que se añade a la biblioteca. Sin ella, se repasan las que ya tiene.")) } }, {}), false, false));
    }
}
