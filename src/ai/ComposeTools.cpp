#include "ai/ComposeTools.h"
#include "i18n/I18n.h"

#include "ai/BackgroundJobs.h"
#include "ai/ToolSupport.h"
#include "compose/Composer.h"
#include "core/Paths.h"
#include "dsp/fx/Effect.h"
#include "dsp/fx/Presets.h"
#include "drums/DrumPattern.h"
#include "instruments/Instrument.h"
#include "library/LibraryIndex.h"
#include "singing/VocalTake.h"
#include "studio/StudioEngine.h"
#include "studio/Timeline.h"
#include "ui/EffectHelp.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

namespace amt::ai
{
    using namespace support;

    namespace
    {
        constexpr double engineRate = 48000.0;      // el motor sin tarjeta trabaja a 48 kHz
        constexpr int maxBar = 9999;
        constexpr int maxNotesPerCall = 20000;
        constexpr std::size_t maxReadNotes = 4000;

        // --- Biblioteca ---------------------------------------------------------------------
        /** Instrumentos SFZ y SoundFont que el usuario tiene en la biblioteca del programa (library.xml). */
        std::vector<library::LibraryEntry> libraryInstruments (const juce::File& libraryFile)
        {
            std::vector<library::LibraryEntry> out;
            if (libraryFile == juce::File() || ! libraryFile.existsAsFile() || libraryFile.getSize() > 32 * 1024 * 1024)
                return out;
            auto xml = juce::XmlDocument::parse (libraryFile);
            if (xml == nullptr || ! xml->hasTagName ("AMTLIBRARY"))
                return out;
            if (auto* s = xml->getChildByName ("SAMPLES"))
                for (auto* e : s->getChildWithTagNameIterator ("ENTRY"))
                {
                    const auto kind = e->getStringAttribute ("kind");
                    if (kind != "sf2" && kind != "sfz")
                        continue;
                    library::LibraryEntry entry;
                    entry.kind = kind == "sf2" ? library::EntryKind::sf2 : library::EntryKind::sfz;
                    entry.name = e->getStringAttribute ("name").toStdString();
                    entry.location = e->getStringAttribute ("location").toStdString();
                    entry.vendor = e->getStringAttribute ("vendor").toStdString();
                    if (! entry.location.empty())
                        out.push_back (std::move (entry));
                }
            return out;
        }

        juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
        /** Texto para leer (descripciones): en el idioma elegido. Los nombres se quedan con str(). */
        juce::String readable (const std::string& s) { return juce::String::fromUTF8 (amt::i18n::tr (s).c_str()); }

        std::unique_ptr<instruments::Instrument> loadLibraryInstrument (const library::LibraryEntry& entry, juce::String& error)
        {
            const juce::File file (str (entry.location));
            if (! file.existsAsFile())
            {
                error = u ("ya no existe el archivo ") + file.getFullPathName();
                return nullptr;
            }
            auto instrument = entry.kind == library::EntryKind::sf2 ? instruments::createSf2Instrument (file, error)
                                                                     : instruments::createSfzInstrument (file, error);
            if (instrument != nullptr)
                instrument->setSource (file.getFullPathName());
            return instrument;
        }

        const char* const gmPrograms[128] = {
            "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano", "Electric Piano 1", "Electric Piano 2",
            "Harpsichord", "Clavinet", "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone", "Tubular Bells", "Dulcimer",
            "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ", "Accordion", "Harmonica", "Tango Accordion",
            "Acoustic Guitar (nylon)", "Acoustic Guitar (steel)", "Electric Guitar (jazz)", "Electric Guitar (clean)", "Electric Guitar (muted)",
            "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics", "Acoustic Bass", "Electric Bass (finger)", "Electric Bass (pick)",
            "Fretless Bass", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2", "Violin", "Viola", "Cello", "Contrabass",
            "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani", "String Ensemble 1", "String Ensemble 2", "Synth Strings 1",
            "Synth Strings 2", "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit", "Trumpet", "Trombone", "Tuba", "Muted Trumpet",
            "French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2", "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe",
            "English Horn", "Bassoon", "Clarinet", "Piccolo", "Flute", "Recorder", "Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle",
            "Ocarina", "Lead 1 (square)", "Lead 2 (sawtooth)", "Lead 3 (calliope)", "Lead 4 (chiff)", "Lead 5 (charang)", "Lead 6 (voice)",
            "Lead 7 (fifths)", "Lead 8 (bass + lead)", "Pad 1 (new age)", "Pad 2 (warm)", "Pad 3 (polysynth)", "Pad 4 (choir)", "Pad 5 (bowed)",
            "Pad 6 (metallic)", "Pad 7 (halo)", "Pad 8 (sweep)", "FX 1 (rain)", "FX 2 (soundtrack)", "FX 3 (crystal)", "FX 4 (atmosphere)",
            "FX 5 (brightness)", "FX 6 (goblins)", "FX 7 (echoes)", "FX 8 (sci-fi)", "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba",
            "Bagpipe", "Fiddle", "Shanai", "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum",
            "Reverse Cymbal", "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot"
        };

        std::optional<int> gmProgramFromName (const juce::String& name)
        {
            const auto wanted = library::normaliseForSearch (name.toStdString());
            int found = -1, matches = 0;
            for (int i = 0; i < 128; ++i)
            {
                const auto candidate = library::normaliseForSearch (gmPrograms[i]);
                if (candidate == wanted)
                    return i;
                if (candidate.find (wanted) != std::string::npos)
                {
                    found = i;
                    ++matches;
                }
            }
            if (matches == 1)
                return found;
            return std::nullopt;
        }

        // --- Información de la canción (cancion.json, junto al proyecto) --------------------
        struct SongInfo
        {
            juce::String title, artist, key, notes, lyrics;
        };

        juce::File songInfoFile (const juce::File& folder) { return folder.getChildFile ("cancion.json"); }

        SongInfo readSongInfo (const juce::File& folder)
        {
            SongInfo info;
            const auto file = songInfoFile (folder);
            if (! file.existsAsFile() || file.getSize() > 1024 * 1024)
                return info;
            const auto json = juce::JSON::parse (file);
            info.title = json.getProperty ("title", {}).toString();
            info.artist = json.getProperty ("artist", {}).toString();
            info.key = json.getProperty ("key", {}).toString();
            info.notes = json.getProperty ("notes", {}).toString();
            info.lyrics = json.getProperty ("lyrics", {}).toString();
            return info;
        }

        juce::String writeSongInfo (const juce::File& folder, const SongInfo& info)
        {
            auto o = obj();
            o->setProperty ("title", info.title);
            o->setProperty ("artist", info.artist);
            o->setProperty ("key", info.key);
            o->setProperty ("notes", info.notes);
            o->setProperty ("lyrics", info.lyrics);
            const auto file = songInfoFile (folder);
            juce::TemporaryFile temp (file);
            if (! temp.getFile().replaceWithText (juce::JSON::toString (juce::var (o.get())), false, false, "\n")
                || ! temp.overwriteTargetFileWithTemporary())
                return u ("No se pudo guardar ") + file.getFullPathName();
            return {};
        }

        std::optional<theory::Key> parseKey (const juce::String& text)
        {
            auto t = text.trim();
            if (t.isEmpty())
                return std::nullopt;
            bool minor = false;
            for (const auto* word : { " minor", " menor", " min" })
                if (t.endsWithIgnoreCase (word))
                {
                    minor = true;
                    t = t.dropLastCharacters (static_cast<int> (std::char_traits<char>::length (word))).trim();
                }
            for (const auto* word : { " major", " mayor", " maj" })
                if (t.endsWithIgnoreCase (word))
                    t = t.dropLastCharacters (static_cast<int> (std::char_traits<char>::length (word))).trim();
            const auto chord = compose::parseChord (t.toStdString());
            if (! chord)
                return std::nullopt;
            const auto& type = theory::chordTypes()[static_cast<size_t> (chord->type)];
            minor = minor || juce::String (type.id) == "m";
            return theory::Key { chord->root, minor };
        }

        // --- Tomas MIDI encajadas en su tramo -------------------------------------------------------
        /**
            Al pasar de segundos a muestras, una toma MIDI puede quedar una o dos muestras más larga que el
            tramo [from, to) que se pidió. Esas muestras tapan el principio de la toma que empieza justo en
            'to' y su primer golpe deja de sonar. Una toma no puede pasarse de 'to' por redondeo.
        */
        constexpr std::int64_t maxRoundingSliver = 4;

        void fitPlacedClip (studio::StudioEngine& e, int trackIndex, int clipId, std::int64_t start, std::int64_t length)
        {
            const auto& clips = e.getTrack (trackIndex).clips;
            for (size_t i = 0; i < clips.size(); ++i)
                if (clips[i].clipId == clipId && clips[i].start == start && clips[i].length != length)
                {
                    auto edited = clips[i];
                    edited.length = length;
                    e.setClipEdit (trackIndex, static_cast<int> (i), edited, u ("Ajustar toma"));
                    return;
                }
        }

        /**
            Proyectos escritos antes de esta corrección: recorta las tomas MIDI que se meten unas pocas
            muestras (redondeo) en la siguiente. Devuelve cuántas ha recortado.
        */
        int trimRoundingOverlaps (studio::StudioEngine& e)
        {
            int trimmed = 0;
            for (int t = 0; t < e.getNumTracks(); ++t)
            {
                if (! e.getTrack (t).isMidi())
                    continue;
                bool changed = true;
                while (changed)
                {
                    changed = false;
                    const auto clips = e.getTrack (t).clips;
                    for (size_t i = 0; i < clips.size() && ! changed; ++i)
                        for (size_t j = 0; j < clips.size() && ! changed; ++j)
                        {
                            if (i == j)
                                continue;
                            const auto& a = clips[i];
                            const auto& b = clips[j];
                            const auto overlap = a.end() - b.start;
                            if (b.start > a.start && overlap > 0 && overlap <= maxRoundingSliver
                                && b.start - a.start >= studio::minClipLength)
                            {
                                auto edited = a;
                                edited.length = b.start - a.start;
                                e.setClipEdit (t, static_cast<int> (i), edited, u ("Ajustar toma"));
                                ++trimmed;
                                changed = true;
                            }
                        }
                }
            }
            return trimmed;
        }

        /** Un motor sin tarjeta de sonido, que carga los instrumentos de la biblioteca (solo los que el usuario tiene en ella). */
        void prepareEngine (studio::StudioEngine& engine, std::function<juce::File()> libraryFile)
        {
            engine.prepare (engineRate, studio::StudioEngine::maxChunk, 0, 0);
            engine.setInstrumentLoader ([library = std::move (libraryFile)] (const studio::InstrumentRef& ref, double, int,
                                                 std::function<void (std::unique_ptr<instruments::Instrument>, const juce::String&)> done)
            {
                const auto kind = static_cast<library::EntryKind> (ref.kind.getIntValue());
                if (kind == library::EntryKind::pluginInstrument || kind == library::EntryKind::pluginEffect)
                {
                    done (nullptr, u ("los plugins VST3 solo se cargan dentro del programa"));
                    return;
                }
                for (const auto& entry : libraryInstruments (library()))
                    if (entry.kind == kind && str (entry.location) == ref.location)
                    {
                        juce::String error;
                        auto instrument = loadLibraryInstrument (entry, error);
                        done (std::move (instrument), error);
                        return;
                    }
                done (nullptr, u ("no está en la biblioteca del programa"));
            });
        }
    }

    // =====================================================================================
    // Sesión
    // =====================================================================================
    struct ComposeSession::Impl
    {
        std::unique_ptr<studio::StudioEngine> engine;
        juce::File folder;
        std::size_t stamp = 0;
        juce::File libraryFile;
        /** Voz que se está cantando en segundo plano. El trabajo solo escribe 'audio'; en el proyecto la pone el hilo de las herramientas. */
        struct PendingVocal
        {
            juce::String job;
            juce::File folder;
            int trackId = 0;                    // pista de audio elegida (0: una nueva)
            juce::String trackName;
            std::int64_t melodyStart = 0;
            singing::VocalPlan plan;
            std::shared_ptr<singing::SungAudio> audio;
        };
        std::vector<PendingVocal> vocals;
        std::shared_ptr<singing::Singer> singer = std::make_shared<singing::Singer>();     // modelos cargados: solo lo usa el trabajo en marcha

        juce::StringArray notices;     // avisos al abrir (instrumentos que faltan...) para la siguiente respuesta

        static std::size_t stampOf (const juce::File& projectFolder)
        {
            juce::MemoryBlock data;
            projectFolder.getChildFile ("project.xml").loadFileAsData (data);
            return std::hash<std::string> {} (std::string (static_cast<const char*> (data.getData()), data.getSize()));
        }

        studio::StudioEngine& ensure()
        {
            if (engine == nullptr)
            {
                engine = std::make_unique<studio::StudioEngine>();
                prepareEngine (*engine, [this] { return libraryFile; });
            }
            return *engine;
        }

        juce::String open (const juce::File& projectFolder)
        {
            if (engine != nullptr && engine->hasProject() && folder == projectFolder && stamp == stampOf (projectFolder))
                return {};
            auto& e = ensure();
            const auto problems = e.openProject (projectFolder);
            if (! e.hasProject())
            {
                folder = juce::File();
                return problems.isNotEmpty() ? problems : u ("No se pudo abrir el proyecto.");
            }
            folder = projectFolder;
            stamp = stampOf (projectFolder);
            if (const int trimmed = trimRoundingOverlaps (e); trimmed > 0)
            {
                e.markDirty();
                notices.add (u ("Se han ajustado ") + juce::String (trimmed)
                             + u (" tomas MIDI que tapaban por una o dos muestras el primer golpe de la siguiente. Se guarda con el próximo cambio."));
            }
            notices.addArray (e.takeWarnings());
            notices.removeDuplicates (false);
            return {};
        }

        juce::String create (const juce::File& projectFolder, double tempo, int beatsPerBar)
        {
            auto& e = ensure();
            if (auto error = e.newProject (projectFolder); error.isNotEmpty())
            {
                folder = juce::File();
                return error;
            }
            // Sin las pistas de grabación del proyecto nuevo: la IA crea las que necesita
            while (e.getNumTracks() > 0)
                e.removeTrack (e.getNumTracks() - 1);
            e.setTempo (tempo);
            e.setBeatsPerBar (beatsPerBar);
            folder = projectFolder;
            return save();
        }

        juce::String save()
        {
            if (engine == nullptr || ! engine->hasProject())
                return u ("No hay ningún proyecto abierto.");
            auto error = engine->saveProject();
            stamp = stampOf (folder);
            notices.addArray (engine->takeWarnings());
            notices.removeDuplicates (false);
            return error;
        }
    };

    ComposeSession::ComposeSession() : impl (std::make_unique<Impl>()) {}
    ComposeSession::~ComposeSession() = default;

    namespace
    {
        // --- Proyecto y posiciones ------------------------------------------------------------
        struct Project
        {
            ComposeSession::Impl& session;
            studio::StudioEngine& engine;
            juce::File folder;

            const studio::TempoMap& map() const { return engine.getTempoMap(); }
            double tempo() const { return engine.getTempo(); }
            int beatsPerBar() const { return engine.getBeatsPerBar(); }
            // La canción puede cambiar de tempo y de compás: los pulsos se cuentan desde el principio y se pasan
            // a muestras y a compases siempre con el mapa
            std::int64_t toSamples (double beats) const { return map().sampleAtBeat (beats, engineRate); }
            double toBeats (std::int64_t samples) const { return map().beatAt (samples, engineRate); }
            double barToBeat (int bar, double beat = 1.0) const { return map().beatOfBar (bar) + (beat - 1.0); }
            /** Compás con decimales (1 = el principio). */
            double toBar (double beat) const { return map().fractionalBar (beat); }
            int beatsPerBarAt (double beat) const { return map().beatsPerBarOfBar (map().positionAtBeat (beat).bar); }
            double tempoAt (double beat) const { return map().bpmAtSeconds (map().secondsAtBeat (beat)); }
            /** Un cambio hecho a medias: la próxima llamada vuelve a leer el proyecto del disco. */
            ToolOutcome discard (const juce::String& error) { session.stamp = 0; return fail (error); }
        };

        /** Carpeta de un proyecto: ruta completa, dentro de las carpetas permitidas y (si 'write') escritura activada. */
        juce::String checkProjectFolder (const ToolContext& ctx, const juce::String& path, bool write, juce::File& out)
        {
            if (! isFullPath (path))
                return u ("Usa la ruta completa de la carpeta del proyecto: «") + path + u ("».");
            out = juce::File (path);
            if (write && ctx.allowedFolders.isEmpty())
                return u ("La escritura está desactivada: arranca el servidor con --allow <carpeta> para componer en esa carpeta.");
            if (! ctx.allowedFolders.isEmpty() && ! isInsideFolders (out, ctx.allowedFolders))
                return u ("El proyecto está fuera de las carpetas permitidas.") + allowedFoldersHint (ctx);
            return {};
        }

        /** Sesión de la llamada: la del servidor (se mantiene abierta) o una de usar y tirar. */
        struct SessionHolder
        {
            std::shared_ptr<ComposeSession> session;
            explicit SessionHolder (const ToolContext& ctx)
                : session (ctx.compose != nullptr ? ctx.compose : std::make_shared<ComposeSession>())
            {
                session->impl->libraryFile = ctx.libraryFile;
            }
            ComposeSession::Impl& impl() { return *session->impl; }
        };

        std::optional<Project> openProject (SessionHolder& holder, const ToolContext& ctx, const juce::var& args, bool write, juce::String& error)
        {
            const auto path = text (args, "project", error);
            if (! path)
                return std::nullopt;
            juce::File folder;
            if (error = checkProjectFolder (ctx, *path, write, folder); error.isNotEmpty())
                return std::nullopt;
            if (! folder.getChildFile ("project.xml").existsAsFile())
            {
                error = u ("No hay ningún proyecto en «") + folder.getFullPathName() + u ("» (créalo con create_project).");
                return std::nullopt;
            }
            if (error = holder.impl().open (folder); error.isNotEmpty())
                return std::nullopt;
            return Project { holder.impl(), *holder.impl().engine, folder };
        }

        // --- Argumentos de composición -------------------------------------------------------------
        std::optional<int> integer (const juce::var& args, const char* key, int lo, int hi, juce::String& error)
        {
            const auto v = number (args, key, lo, hi, error);
            if (! v)
                return std::nullopt;
            if (std::abs (*v - std::round (*v)) > 1.0e-9)
            {
                error = u ("«") + key + u ("» tiene que ser un número entero.");
                return std::nullopt;
            }
            return static_cast<int> (std::lround (*v));
        }

        /** Pista por número (desde 1) o por nombre (sin distinguir mayúsculas). */
        int trackIndex (const studio::StudioEngine& e, const juce::var& args, const char* key, juce::String& error)
        {
            const auto v = args.getProperty (key, juce::var());
            if (v.isVoid() || v.isUndefined())
            {
                error = u ("Falta el argumento «") + key + u ("» (número de pista desde 1, o su nombre).");
                return -1;
            }
            if (v.isString())
            {
                int found = -1, matches = 0;
                for (int i = 0; i < e.getNumTracks(); ++i)
                    if (e.getTrack (i).name.equalsIgnoreCase (v.toString().trim()))
                    {
                        found = i;
                        ++matches;
                    }
                if (matches == 1)
                    return found;
                error = matches == 0 ? u ("No hay ninguna pista llamada «") + v.toString() + u ("».")
                                     : u ("Hay varias pistas llamadas «") + v.toString() + u ("»: usa su número.");
                return -1;
            }
            if (v.isInt() || v.isInt64() || v.isDouble())
            {
                const double d = static_cast<double> (v);
                const int n = static_cast<int> (std::lround (d));
                if (std::abs (d - n) < 1.0e-9 && n >= 1 && n <= e.getNumTracks())
                    return n - 1;
                error = u ("No existe la pista ") + juce::String (d) + u (" (el proyecto tiene ") + juce::String (e.getNumTracks()) + u (").");
                return -1;
            }
            error = u ("«") + key + u ("» tiene que ser el número de la pista o su nombre.");
            return -1;
        }

        /** Lista de pistas ("tracks"): números o nombres. Sin el argumento, todas. */
        std::vector<int> trackList (const studio::StudioEngine& e, const juce::var& args, juce::String& error)
        {
            std::vector<int> out;
            const auto v = args.getProperty ("tracks", juce::var());
            if (v.isVoid() || v.isUndefined())
            {
                for (int i = 0; i < e.getNumTracks(); ++i)
                    out.push_back (i);
                return out;
            }
            if (! v.isArray() || v.getArray()->isEmpty())
            {
                error = u ("«tracks» tiene que ser una lista de pistas (números o nombres).");
                return {};
            }
            for (const auto& item : *v.getArray())
            {
                auto wrapper = obj();
                wrapper->setProperty ("t", item);
                const int index = trackIndex (e, juce::var (wrapper.get()), "t", error);
                if (index < 0)
                    return {};
                if (std::find (out.begin(), out.end(), index) == out.end())
                    out.push_back (index);
            }
            return out;
        }

        bool isMidiTrack (const studio::StudioEngine& e, int index)
        {
            return e.getTrack (index).isMidi() && e.getTrack (index).instrument != nullptr;
        }

        juce::String trackType (const studio::StudioEngine& e, int index)
        {
            if (e.getTrack (index).isBus())
                return "bus";
            if (! isMidiTrack (e, index))
                return "audio";
            return e.isDrumTrack (index) ? "drums" : "midi";
        }

        double toDb (float linear) { return linear > 0.0f ? 20.0 * std::log10 (static_cast<double> (linear)) : -std::numeric_limits<double>::infinity(); }
        float fromDb (double db) { return db <= -60.0 ? 0.0f : static_cast<float> (std::pow (10.0, db / 20.0)); }

        /** Posición de inicio: "bar" (desde 1) y "beat" (desde 1, puede tener decimales). */
        std::optional<double> startBeat (const Project& p, const juce::var& args, juce::String& error)
        {
            const auto bar = integer (args, "bar", 1, maxBar, error);
            const auto beat = number (args, "beat", 1.0, 17.0, error);
            if (error.isNotEmpty())
                return std::nullopt;
            if (const int beats = p.map().beatsPerBarOfBar (bar.value_or (1)); beat && *beat >= beats + 1.0)
            {
                error = u ("«beat» va de 1 a ") + juce::String (beats) + u (" (más los decimales).");
                return std::nullopt;
            }
            return p.barToBeat (bar.value_or (1), beat.value_or (1.0));
        }

        // --- Notas que suenan en una pista ------------------------------------------------------------
        /** Notas (en pulsos desde el principio de la canción) que suenan en [fromBeat, toBeat) de una pista MIDI. */
        std::vector<compose::Note> soundingNotes (const Project& p, int index, double fromBeat, double toBeat)
        {
            std::vector<compose::Note> out;
            const auto& track = p.engine.getTrack (index);
            std::vector<studio::PlacedClip> valid;
            for (const auto& tc : track.clips)
                if (const auto clip = p.engine.getClip (tc.clipId); clip != nullptr && clip->isMidi())
                    valid.push_back (tc);
            const auto from = p.toSamples (fromBeat), to = p.toSamples (toBeat);
            for (const auto& seg : studio::resolveOverlaps (studio::placementsOf (valid)))
            {
                const auto clip = p.engine.getClip (seg.clipId);
                const double sr = clip->sampleRate;
                const float gain = std::pow (10.0f, valid[static_cast<size_t> (seg.placement)].gainDb / 20.0f);
                const auto segmentEnd = seg.sourceOffset + seg.length;
                for (const auto& n : clip->midi->notes)
                {
                    const auto on = static_cast<std::int64_t> (std::llround (n.start * sr));
                    if (on < seg.sourceOffset)
                        continue;
                    if (on >= segmentEnd)
                        break;
                    const auto off = std::clamp<std::int64_t> (static_cast<std::int64_t> (std::llround ((n.start + n.length) * sr)), on + 1, segmentEnd);
                    const auto projectOn = seg.start + (on - seg.sourceOffset);
                    if (projectOn < from || projectOn >= to)
                        continue;
                    const double startBeats = p.toBeats (projectOn);
                    out.push_back ({ startBeats, p.toBeats (projectOn + (off - on)) - startBeats, n.pitch,
                                     std::clamp (static_cast<int> (std::lround (n.velocity * gain)), 1, 127) });
                }
            }
            compose::normalise (out);
            return out;
        }

        struct WriteResult
        {
            int written = 0, dropped = 0;
            double startBeat = 0.0, lengthBeats = 0.0;
        };

        /**
            Escribe notas (pulsos relativos a startBeat) en el tramo [startBeat, startBeat + lengthBeats) de una pista MIDI.
            'merge': conserva lo que ya sonaba en el tramo; si no, lo sustituye.
        */
        juce::String writeNotes (Project& p, int index, double start, std::vector<compose::Note> notes, double lengthBeats, bool merge,
                                 const juce::String& description, WriteResult& result)
        {
            if (! isMidiTrack (p.engine, index))
                return u ("La pista ") + juce::String (index + 1) + u (" no es MIDI (crea una con add_track type=midi o drums).");
            if (notes.size() > static_cast<size_t> (maxNotesPerCall))
                return u ("Demasiadas notas en una llamada (como mucho ") + juce::String (maxNotesPerCall) + ").";
            if (const auto locked = p.engine.clipsLocked (index); locked.isNotEmpty())
                return locked;
            const double bpb = p.beatsPerBarAt (start);
            if (lengthBeats <= 0.0)
                lengthBeats = std::max (bpb, std::ceil (compose::endOfNotes (notes) / bpb - 1.0e-9) * bpb);
            if (p.toBar (start + lengthBeats) > maxBar + 1.0)
                return u ("Se pasa del compás ") + juce::String (maxBar) + ".";

            // Lo que no cabe en el tramo se descarta; lo que se sale por el final se acorta
            std::vector<compose::Note> kept;
            for (auto n : notes)
            {
                if (n.start >= lengthBeats - 1.0e-9 || n.start < 0.0)
                {
                    ++result.dropped;
                    continue;
                }
                n.length = std::min (n.length, lengthBeats - n.start);
                kept.push_back (n);
            }
            if (merge)
                for (auto n : soundingNotes (p, index, start, start + lengthBeats))
                {
                    n.start -= start;
                    n.length = std::min (n.length, lengthBeats - n.start);
                    kept.push_back (n);
                }
            compose::normalise (kept);

            const auto from = p.toSamples (start), to = p.toSamples (start + lengthBeats);
            p.engine.eraseRange (index, index, from, to, description);
            result.startBeat = start;
            result.lengthBeats = lengthBeats;
            if (kept.empty())
                return {};

            const int clipIndex = p.engine.addMidiClip (index, from, to - from);
            if (clipIndex < 0)
                return u ("No se pudo crear la toma MIDI.");
            const int clipId = p.engine.getTrack (index).clips[static_cast<size_t> (clipIndex)].clipId;
            // La toma mide exactamente las muestras del tramo (to - from), no los segundos de lengthBeats: los
            // pulsos no caen en muestras enteras y, si la toma se pasara una muestra, taparía el primer golpe
            // de la toma que empieza en 'to'.
            studio::MidiSequence seq;
            // Cada nota va en la muestra que le toca contando desde el principio de la canción, como las barras de
            // compás: si no, la primera de un compás podía quedar una muestra antes y perderse al copiarlo.
            auto secondsAt = [&] (double beat) { return static_cast<double> (p.toSamples (start + beat) - from) / engineRate; };
            const double clipSeconds = static_cast<double> (to - from) / engineRate;
            for (const auto& n : kept)
            {
                const double length = std::max (studio::minNoteLength, secondsAt (n.start + n.length) - secondsAt (n.start));
                const double noteStart = std::min (secondsAt (n.start), std::max (0.0, clipSeconds - studio::minNoteLength));
                seq.notes.push_back ({ noteStart, std::max (studio::minNoteLength, std::min (length, clipSeconds - noteStart)), n.pitch, n.velocity });
            }
            seq.length = clipSeconds;
            seq.normalise();
            seq.length = std::max (seq.length, clipSeconds);
            int newClipId = clipId;
            if (auto error = p.engine.replaceClipMidi (index, clipId, seq, description, &newClipId); error.isNotEmpty())
                return error;
            fitPlacedClip (p.engine, index, newClipId, from, to - from);     // red de seguridad: no debería hacer falta
            result.written = static_cast<int> (seq.notes.size());
            return {};
        }

        juce::var writeResultVar (const Project& p, int index, const WriteResult& r)
        {
            auto o = obj();
            o->setProperty ("track", index + 1);
            o->setProperty ("from_bar", num (p.toBar (r.startBeat), 3));
            o->setProperty ("bars", num (p.toBar (r.startBeat + r.lengthBeats) - p.toBar (r.startBeat), 3));
            o->setProperty ("notes_written", r.written);
            if (r.dropped > 0)
                o->setProperty ("notes_outside_dropped", r.dropped);
            return juce::var (o.get());
        }

        ToolOutcome finish (Project& p, juce::DynamicObject::Ptr o, const juce::String& summary)
        {
            if (auto error = p.session.save(); error.isNotEmpty())
                return fail (error);
            if (! p.session.notices.isEmpty())
            {
                juce::Array<juce::var> warnings;
                for (const auto& w : p.session.notices)
                    warnings.add (w);
                o->setProperty ("warnings", warnings);
                p.session.notices.clear();
            }
            return ok (o, summary);
        }

        // --- Instrumentos ------------------------------------------------------------------------------
        /**
            Pone el instrumento de "instrument" en una pista MIDI:
            { "source": "builtin" } o { "source": "library", "name" | "location", "gm_program" | "gm_name" | "preset" }.
        */
        juce::String applyInstrument (Project& p, int index, const juce::var& spec, bool drums, const ToolContext& ctx, juce::String& chosen)
        {
            if (! spec.isObject())
                return u ("«instrument» tiene que ser un objeto, p. ej. {\"source\":\"library\",\"name\":\"GeneralUser GS\",\"gm_program\":0}.");
            juce::String error = unknownArguments (spec, { "source", "name", "location", "gm_program", "gm_name", "preset" });
            if (error.isNotEmpty())
                return error;
            const auto source = spec.getProperty ("source", "builtin").toString();
            if (source == "builtin")
            {
                studio::InstrumentRef ref;
                ref.kind = drums ? "builtin-drums" : "builtin";
                ref.name = drums ? u ("Batería incluida") : u ("Sintetizador incluido");
                p.engine.setTrackInstrument (index, nullptr, ref, drums);
                chosen = ref.name;
                return {};
            }
            if (source != "library")
                return u ("«source» tiene que ser \"builtin\" o \"library\".");

            const auto entries = libraryInstruments (ctx.libraryFile);
            if (entries.empty())
                return u ("La biblioteca del programa no tiene instrumentos SFZ ni SoundFont. Descarga «GeneralUser GS» en Biblioteca de contenido "
                          "(dentro de AudioMasterTool) o usa {\"source\":\"builtin\"}.");
            const auto wantedLocation = spec.getProperty ("location", {}).toString();
            const auto wantedName = library::normaliseForSearch (spec.getProperty ("name", {}).toString().toStdString());
            const library::LibraryEntry* entry = nullptr;
            int matches = 0;
            for (const auto& e : entries)
            {
                if (wantedLocation.isNotEmpty())
                {
                    if (str (e.location) == wantedLocation)
                    {
                        entry = &e;
                        matches = 1;
                    }
                    continue;
                }
                const auto name = library::normaliseForSearch (e.name);
                if (! wantedName.empty() && name == wantedName)
                {
                    entry = &e;
                    matches = 1;
                    break;
                }
                if (wantedName.empty() || name.find (wantedName) != std::string::npos)
                {
                    entry = &e;
                    ++matches;
                }
            }
            if (entry == nullptr || matches != 1)
                return matches > 1 ? u ("Hay varios instrumentos que encajan: indica «name» exacto o «location» (list_instruments).")
                                   : u ("No está ese instrumento en la biblioteca (mira list_instruments).");

            auto instrument = loadLibraryInstrument (*entry, error);
            if (instrument == nullptr)
                return u ("No se pudo cargar «") + str (entry->name) + "»: " + error;

            const auto names = instrument->programNames();
            if (spec.hasProperty ("gm_program") || spec.hasProperty ("gm_name"))
            {
                if (entry->kind != library::EntryKind::sf2)
                    return u ("«gm_program» solo sirve con SoundFonts (.sf2).");
                int program = -1;
                if (spec.hasProperty ("gm_program"))
                {
                    const auto v = spec.getProperty ("gm_program", {});
                    program = (v.isInt() || v.isInt64() || v.isDouble()) ? static_cast<int> (v) : -1;
                    if (program < 0 || program > 127)
                        return u ("«gm_program» va de 0 a 127 (General MIDI: 0 piano, 33 bajo eléctrico, 48 cuerdas...).");
                }
                else if (const auto byName = gmProgramFromName (spec.getProperty ("gm_name", {}).toString()))
                    program = *byName;
                else
                    return u ("No se reconoce «gm_name» (usa un nombre General MIDI de list_instruments).");
                if (drums)
                    return u ("En una pista de batería el SoundFont usa su kit (canal 10): no indiques programa.");
                if (! instrument->selectGeneralMidiProgram (program))
                    return u ("Este SoundFont no tiene el programa General MIDI ") + juce::String (program) + ".";
            }
            else if (spec.hasProperty ("preset"))
            {
                const auto v = spec.getProperty ("preset", {});
                int preset = -1;
                if (v.isInt() || v.isInt64() || v.isDouble())
                    preset = static_cast<int> (v);
                else
                    for (int k = 0; k < names.size(); ++k)
                        if (names[k].equalsIgnoreCase (v.toString().trim()))
                            preset = k;
                if (preset < 0 || preset >= names.size())
                    return u ("No existe ese «preset» (list_instruments con presets_of lo lista).");
                instrument->selectProgram (preset);
            }

            studio::InstrumentRef ref;
            ref.kind = juce::String (static_cast<int> (entry->kind));
            ref.location = str (entry->location);
            ref.name = str (entry->name);
            ref.program = names.isEmpty() || drums ? -1 : instrument->currentProgram();   // la batería usa el kit del canal 10
            chosen = ref.name;
            if (ref.program >= 0 && ref.program < names.size() && ! drums)
                chosen << " (" << names[ref.program] << ")";
            p.engine.setTrackInstrument (index, std::move (instrument), ref, drums);
            return {};
        }

        juce::var instrumentVar (const studio::StudioEngine& e, int index)
        {
            auto o = obj();
            const auto ref = e.getTrackInstrumentRef (index);
            const bool builtin = ref.kind == "builtin" || ref.kind == "builtin-drums";
            o->setProperty ("source", builtin ? "builtin" : "library");
            o->setProperty ("name", ref.name.isNotEmpty() ? ref.name : (ref.kind == "builtin-drums" ? u ("Batería incluida") : u ("Sintetizador incluido")));
            if (! builtin)
                o->setProperty ("location", ref.location);
            if (e.isDrumTrack (index) && ! builtin)
                o->setProperty ("preset_name", u ("Kit de batería del canal 10"));
            else if (auto* inst = e.getTrackInstrument (index); inst != nullptr && ref.program >= 0)
            {
                const auto names = inst->programNames();
                o->setProperty ("preset", ref.program);
                if (ref.program < names.size())
                    o->setProperty ("preset_name", names[ref.program]);
            }
            const bool loaded = e.getTrackInstrument (index) != nullptr
                                && (builtin || e.getTrackInstrument (index)->kind() != instruments::Instrument::Kind::builtin);
            o->setProperty ("loaded", loaded);
            return juce::var (o.get());
        }

        // --- Efectos ------------------------------------------------------------------------------------
        /** 'engine': para decir qué pista manda en los sidechain (nullptr en el máster). */
        juce::var chainVar (fx::EffectChain& chain, const studio::StudioEngine* engine)
        {
            juce::Array<juce::var> list;
            for (int k = 0; k < chain.size(); ++k)
                if (auto* slot = chain.getSlot (k))
                {
                    auto o = obj();
                    o->setProperty ("name", slot->getName());
                    if (auto* builtin = dynamic_cast<fx::BuiltinSlot*> (slot))
                    {
                        auto& effect = builtin->getEffect();
                        const auto& d = effect.descriptor();
                        o->setProperty ("id", juce::String (d.id));
                        auto params = obj();
                        for (int i = 0; i < effect.numParams(); ++i)
                            params->setProperty (juce::String (d.params[static_cast<size_t> (i)].id), num (effect.getParam (i), 3));
                        o->setProperty ("params", juce::var (params.get()));
                        if (engine != nullptr && slot->acceptsKey())
                        {
                            const int key = slot->getKeyTrack();
                            const int source = key > 0 ? engine->trackIndexForId (key) : -1;
                            o->setProperty ("sidechain_track", source >= 0 ? juce::var (source + 1)
                                                               : key == fx::ChainSlot::ownKeyTrack ? juce::var ("self") : juce::var());
                        }
                    }
                    else
                    {
                        o->setProperty ("plugin", true);
                        if (dynamic_cast<fx::MissingPluginSlot*> (slot) != nullptr)
                            o->setProperty ("loaded", false);       // no suena desde aquí, pero se conserva en el proyecto
                    }
                    o->setProperty ("bypassed", slot->isBypassed());
                    list.add (juce::var (o.get()));
                }
            return list;
        }

        /**
            Cadena de pedales a partir de un preset de fábrica o de una lista [{id, params}].
            'targetTrack' es la pista a la que va (-1: el máster, que no admite sidechain_track).
        */
        std::unique_ptr<juce::XmlElement> chainXml (const studio::StudioEngine& engine, int targetTrack, const juce::var& args,
                                                    const char* presetKey, const char* effectsKey, juce::String& error, juce::String& description)
        {
            const auto presetName = text (args, presetKey, error, false);
            const auto effects = args.getProperty (effectsKey, juce::var());
            if (error.isNotEmpty())
                return nullptr;
            const bool hasEffects = ! (effects.isVoid() || effects.isUndefined());
            if (presetName && hasEffects)
            {
                error = u ("Usa «") + presetKey + u ("» o «") + effectsKey + u ("», no los dos.");
                return nullptr;
            }
            auto xml = std::make_unique<juce::XmlElement> ("CHAIN");
            if (presetName)
            {
                const auto wanted = library::normaliseForSearch (presetName->toStdString());
                const dsp::fx::Preset* found = nullptr;
                for (const auto& preset : dsp::fx::factoryPresets())
                    if (library::normaliseForSearch (preset.name) == wanted)
                        found = &preset;
                if (found == nullptr)
                {
                    error = u ("No existe el preset «") + *presetName + u ("» (list_effects los lista).");
                    return nullptr;
                }
                for (const auto& pedal : found->pedals)
                {
                    auto* px = xml->createNewChildElement ("PEDAL");
                    px->setAttribute ("type", juce::String (pedal.effectId));
                    px->setAttribute ("bypass", pedal.bypassed);
                    for (const auto& [id, value] : pedal.values)
                    {
                        auto* param = px->createNewChildElement ("PARAM");
                        param->setAttribute ("id", juce::String (id));
                        param->setAttribute ("value", static_cast<double> (value));
                    }
                }
                description = u ("preset «") + str (found->name) + u ("»");
                return xml;
            }
            if (! hasEffects)
                return nullptr;
            if (! effects.isArray() || effects.getArray()->size() > 16)
            {
                error = u ("«") + effectsKey + u ("» tiene que ser una lista de hasta 16 pedales: [{\"id\":\"compressor\",\"params\":{\"threshold\":-18}}].");
                return nullptr;
            }
            juce::StringArray names;
            for (const auto& item : *effects.getArray())
            {
                if (! item.isObject())
                {
                    error = u ("Cada pedal es un objeto con «id» y, si quieres, «params» y «bypassed».");
                    return nullptr;
                }
                if (error = unknownArguments (item, { "id", "params", "bypassed", "sidechain_track" }); error.isNotEmpty())
                    return nullptr;
                const auto id = item.getProperty ("id", {}).toString();
                const auto* d = dsp::fx::findEffect (id.toStdString());
                if (d == nullptr)
                {
                    error = u ("No existe el pedal «") + id + u ("» (list_effects los lista).");
                    return nullptr;
                }
                auto* px = xml->createNewChildElement ("PEDAL");
                px->setAttribute ("type", id);
                px->setAttribute ("bypass", static_cast<bool> (item.getProperty ("bypassed", false)));
                if (const auto source = item.getProperty ("sidechain_track", juce::var()); ! (source.isVoid() || source.isUndefined()))
                {
                    const auto effect = dsp::fx::createEffect (id.toStdString());
                    if (targetTrack < 0 || effect == nullptr || ! effect->hasKeyInput())
                    {
                        error = u ("«sidechain_track» solo vale para el pedal «sidechain» de una pista.");
                        return nullptr;
                    }
                    int key = fx::ChainSlot::ownKeyTrack;
                    if (! (source.isString() && source.toString().equalsIgnoreCase ("self")))
                    {
                        const int index = trackIndex (engine, item, "sidechain_track", error);
                        if (index < 0)
                            return nullptr;
                        key = engine.getTrack (index).id;
                        if (index == targetTrack)
                            key = fx::ChainSlot::ownKeyTrack;
                        else if (engine.sidechainWouldLoop (targetTrack, key))
                        {
                            error = u ("Esa pista ya sigue a esta con otro sidechain: no pueden mandar la una en la otra.");
                            return nullptr;
                        }
                    }
                    px->setAttribute ("keyTrack", key);
                }
                const auto params = item.getProperty ("params", juce::var());
                if (! (params.isVoid() || params.isUndefined()))
                {
                    auto* po = params.getDynamicObject();
                    if (po == nullptr)
                    {
                        error = u ("«params» tiene que ser un objeto {id: valor}.");
                        return nullptr;
                    }
                    for (const auto& prop : po->getProperties())
                    {
                        const auto pid = prop.name.toString();
                        const auto info = std::find_if (d->params.begin(), d->params.end(), [&] (const auto& pi) { return pid == pi.id; });
                        if (info == d->params.end())
                        {
                            error = u ("El pedal «") + id + u ("» no tiene el mando «") + pid + u ("».");
                            return nullptr;
                        }
                        double value = 0.0;
                        if (prop.value.isBool())
                            value = static_cast<bool> (prop.value) ? 1.0 : 0.0;
                        else if (prop.value.isInt() || prop.value.isInt64() || prop.value.isDouble())
                            value = static_cast<double> (prop.value);
                        else if (prop.value.isString() && ! info->choices.empty())
                        {
                            const auto choice = std::find_if (info->choices.begin(), info->choices.end(),
                                                              [&] (const char* c) { return prop.value.toString().equalsIgnoreCase (str (c)); });
                            if (choice == info->choices.end())
                            {
                                error = u ("Opción no válida para «") + pid + u ("» del pedal «") + id + u ("».");
                                return nullptr;
                            }
                            value = static_cast<double> (std::distance (info->choices.begin(), choice));
                        }
                        else
                        {
                            error = u ("El valor de «") + pid + u ("» tiene que ser un número.");
                            return nullptr;
                        }
                        if (! std::isfinite (value) || value < info->min - 1.0e-6 || value > info->max + 1.0e-6)
                        {
                            error = u ("«") + pid + u ("» del pedal «") + id + u ("» va de ") + juce::String (info->min) + " a " + juce::String (info->max) + ".";
                            return nullptr;
                        }
                        auto* param = px->createNewChildElement ("PARAM");
                        param->setAttribute ("id", pid);
                        param->setAttribute ("value", value);
                    }
                }
                names.add (str (d->name));
            }
            description = names.isEmpty() ? u ("sin pedales") : names.joinIntoString (" > ");
            return xml;
        }

        // --- Automatización, buses y tempo ------------------------------------------------------------------
        constexpr int maxAutomationPoints = 500;

        bool isGain (const studio::AutomationId& id) { return id.target == studio::AutomationTarget::volume || id.target == studio::AutomationTarget::send; }

        fx::EffectChain& chainAt (const Project& p, int index)
        {
            return index == studio::StudioEngine::masterIndex ? p.engine.getMasterChain() : *p.engine.getTrack (index).chain;
        }

        /** Nombre de un mando para write_automation: "volume", "send:Reverb", "peq.lpFreq" ("2.lpFreq" si hay dos iguales). */
        juce::String parameterName (const Project& p, int index, const studio::AutomationId& id)
        {
            if (id.target == studio::AutomationTarget::send)
            {
                const int bus = p.engine.trackIndexForId (id.item);
                return "send:" + (bus >= 0 ? p.engine.getTrack (bus).name : juce::String());
            }
            if (id.target != studio::AutomationTarget::pedal)
                return studio::automationKey (id.target);
            auto& chain = chainAt (p, index);
            int position = 0, same = 0;
            juce::String kind;
            for (int i = 0; i < chain.size(); ++i)
                if (chain.getSlot (i)->getUid() == id.item)
                {
                    position = i + 1;
                    if (auto* builtin = dynamic_cast<fx::BuiltinSlot*> (chain.getSlot (i)))
                        kind = builtin->getEffect().descriptor().id;
                }
            for (int i = 0; i < chain.size(); ++i)
                if (auto* builtin = dynamic_cast<fx::BuiltinSlot*> (chain.getSlot (i)); builtin != nullptr && kind == builtin->getEffect().descriptor().id)
                    ++same;
            return (kind.isNotEmpty() && same == 1 ? kind : juce::String (position)) + "." + str (id.param);
        }

        /** Los puntos de una curva entre dos posiciones (compás, pulso y valor; volumen y envíos en dB). */
        juce::Array<juce::var> pointsVar (const Project& p, const studio::AutomationLane& lane, std::int64_t from, std::int64_t to, bool& truncated)
        {
            juce::Array<juce::var> points;
            for (const auto& q : lane.points)
            {
                if (q.position < from || q.position >= to)
                    continue;
                if (points.size() >= maxAutomationPoints)
                {
                    truncated = true;
                    break;
                }
                auto point = obj();
                // Media muestra de margen: un punto en la barra se lee en su compás y no en el pulso 5 del anterior
                const double beat = p.toBeats (q.position);
                const auto bar = p.map().positionAtBeat (beat + 0.5 * p.tempoAt (beat) / (60.0 * engineRate) + 1.0e-9).bar;
                point->setProperty ("bar", static_cast<int> (bar));
                point->setProperty ("beat", num (std::max (0.0, beat - p.map().beatOfBar (bar)) + 1.0, 3));
                point->setProperty ("value", isGain (lane.id) ? num (std::max (-60.0, toDb (q.value)), 1) : num (q.value, 3));
                if (q.segment != studio::AutomationSegment::line)
                    point->setProperty ("shape", studio::automationSegmentKey (q.segment));
                if (q.segment == studio::AutomationSegment::curve)
                    point->setProperty ("bend", num (q.bend, 3));
                points.add (juce::var (point.get()));
            }
            return points;
        }

        juce::var laneVar (const Project& p, int index, const studio::AutomationLane& lane, std::int64_t from, std::int64_t to)
        {
            auto o = obj();
            o->setProperty ("control", studio::automationKey (lane.id.target));
            o->setProperty ("parameter", parameterName (p, index, lane.id));
            if (lane.id.target == studio::AutomationTarget::send)
            {
                if (const int bus = p.engine.trackIndexForId (lane.id.item); bus >= 0)
                    o->setProperty ("bus", p.engine.getTrack (bus).name);
            }
            else if (lane.id.target == studio::AutomationTarget::pedal)
            {
                auto& chain = chainAt (p, index);
                for (int i = 0; i < chain.size(); ++i)
                    if (chain.getSlot (i)->getUid() == lane.id.item)
                        o->setProperty ("effect", i + 1);
                o->setProperty ("param", str (lane.id.param));
            }
            if (! lane.enabled)
                o->setProperty ("enabled", false);
            bool truncated = false;
            o->setProperty ("points", pointsVar (p, lane, from, to, truncated));
            if (truncated)
                o->setProperty ("truncated", true);
            return juce::var (o.get());
        }

        juce::var automationVar (const Project& p, int index)
        {
            juce::Array<juce::var> list;
            for (const auto& lane : p.engine.getAutomation (index))
                list.add (laneVar (p, index, lane, 0, std::numeric_limits<std::int64_t>::max()));
            return list;
        }

        /**
            Un punto escrito por la IA: {bar, beat} (o {start}, en pulsos desde 'origin'), value, shape y bend.
            'curves' apunta los que piden curva sin decir cuánto se dobla (se decide al saber los dos extremos).
        */
        juce::String parsePoint (const Project& p, const juce::var& point, const studio::StudioEngine::AutomationInfo& info,
                                 std::optional<double> origin, studio::AutomationPoint& out, bool& autoBend)
        {
            const bool relative = origin.has_value();
            if (! point.isObject())
                return u ("Cada punto es un objeto, p. ej. {\"bar\": 1, \"beat\": 1, \"value\": -10, \"shape\": \"line\"}.");
            if (auto error = relative ? unknownArguments (point, { "start", "bar", "beat", "value", "shape", "bend" })
                                      : unknownArguments (point, { "bar", "beat", "value", "shape", "bend" }); error.isNotEmpty())
                return error;
            juce::String error;
            std::optional<double> at;
            if (relative && point.hasProperty ("start"))
            {
                if (point.hasProperty ("bar") || point.hasProperty ("beat"))
                    return u ("En cada punto usa «start» (pulsos desde el compás inicial) o «bar» y «beat» (compás de la canción), no los dos.");
                if (const auto beats = number (point, "start", 0.0, maxBar * 16.0, error))
                    at = *origin + *beats;
            }
            else if (point.hasProperty ("bar"))
                at = startBeat (p, point, error);
            else
                return relative ? u ("Cada punto necesita «start» (o «bar») y «value».") : u ("Cada punto necesita «bar» y «value».");
            if (error.isNotEmpty())
                return error;

            const bool gain = isGain (info.id);
            const auto raw = point.getProperty ("value", {});
            std::optional<double> value;
            if (raw.isString() && ! info.choices.isEmpty())
            {
                const int choice = info.choices.indexOf (raw.toString().trim(), true);
                if (choice < 0)
                    return u ("«") + info.name + u ("» admite: ") + info.choices.joinIntoString (", ") + ".";
                value = info.min + static_cast<float> (choice);
            }
            else
                value = number (point, "value", gain ? -60.0 : static_cast<double> (info.min), gain ? 3.52 : static_cast<double> (info.max), error);
            const auto shape = text (point, "shape", error, false);
            const auto bend = number (point, "bend", -1.0, 1.0, error);
            if (error.isNotEmpty())
                return error;
            if (! value)
                return relative ? u ("Cada punto necesita «start» (o «bar») y «value».") : u ("Cada punto necesita «bar» y «value».");

            out = { p.toSamples (*at), gain ? fromDb (*value) : static_cast<float> (*value) };
            if (shape && ! studio::automationSegmentFromKey (shape->toStdString(), out.segment))
                return u ("«shape» tiene que ser line (recta), curve (doblada) o step (se mantiene y salta al llegar al siguiente).");
            if (bend && out.segment != studio::AutomationSegment::curve)
                return u ("«bend» solo vale con «shape»: \"curve\".");
            out.bend = static_cast<float> (bend.value_or (0.0));
            autoBend = out.segment == studio::AutomationSegment::curve && ! bend;
            return {};
        }

        /** Lo que se dobla una curva sin «bend»: en volumen, recta en dB (el fundido que se oye parejo); en lo demás, suave. */
        float defaultBend (bool gain, float from, float to)
        {
            if (! gain)
                return 0.4f;
            constexpr double floor = 0.001;       // -60 dB
            const double k = std::log (std::max (floor, static_cast<double> (to)) / std::max (floor, static_cast<double> (from)));
            return static_cast<float> (std::clamp (k / studio::automationMaxBend, -1.0, 1.0));
        }

        juce::String parsePoints (const Project& p, const juce::var& points, const studio::StudioEngine::AutomationInfo& info,
                                  std::optional<double> origin, std::vector<studio::AutomationPoint>& out, std::vector<std::int64_t>& autoBends)
        {
            if (points.getArray()->size() > maxAutomationPoints)
                return u ("Demasiados puntos en una curva (como mucho ") + juce::String (maxAutomationPoints) + ").";
            for (const auto& item : *points.getArray())
            {
                studio::AutomationPoint point;
                bool autoBend = false;
                if (const auto error = parsePoint (p, item, info, origin, point, autoBend); error.isNotEmpty())
                    return error;
                if (std::any_of (out.begin(), out.end(), [&point] (const auto& q) { return q.position == point.position; }))
                    return u ("Hay dos puntos en la misma posición. Para un salto, pon «shape»: \"step\" en el punto anterior.");
                if (autoBend)
                    autoBends.push_back (point.position);
                out.push_back (point);
            }
            std::sort (out.begin(), out.end(), [] (const auto& a, const auto& b) { return a.position < b.position; });
            return {};
        }

        void bendCurves (std::vector<studio::AutomationPoint>& points, const std::vector<std::int64_t>& autoBends, bool gain)
        {
            for (size_t i = 0; i < points.size(); ++i)
                if (std::find (autoBends.begin(), autoBends.end(), points[i].position) != autoBends.end())
                    points[i].bend = defaultBend (gain, points[i].value, i + 1 < points.size() ? points[i + 1].value : points[i].value);
        }

        /** "automation": curvas que se ponen (o se quitan, con points vacío) en una pista o en el máster. */
        juce::String applyAutomation (Project& p, int index, const juce::var& value, int& changed)
        {
            const bool master = index == studio::StudioEngine::masterIndex;
            const auto shape = u ("«automation» es una lista de {\"control\": \"volume\", \"points\": [{\"bar\": 1, \"value\": -10}]}.");
            if (! value.isArray())
                return shape;
            auto& chain = chainAt (p, index);
            for (const auto& item : *value.getArray())
            {
                if (! item.isObject())
                    return shape;
                if (auto error = unknownArguments (item, { "control", "bus", "effect", "param", "points", "enabled" }); error.isNotEmpty())
                    return error;
                juce::String error;
                const auto control = text (item, "control", error);
                const auto enabled = flag (item, "enabled", error);
                if (error.isNotEmpty())
                    return error;
                studio::AutomationId id;
                if (! studio::automationFromKey (control->toStdString(), id.target) || (master && id.target != studio::AutomationTarget::volume && id.target != studio::AutomationTarget::pedal))
                    return master ? u ("«control» del máster tiene que ser volume o pedal.") : u ("«control» tiene que ser volume, pan, mute, send o pedal.");
                if (id.target == studio::AutomationTarget::send)
                {
                    const int bus = trackIndex (p.engine, item, "bus", error);
                    if (bus < 0)
                        return error;
                    id.item = p.engine.getTrack (bus).id;
                    if (p.engine.findSend (index, id.item) == nullptr)
                        return u ("La pista no tiene ningún envío a ese bus: ponlo antes con «sends».");
                }
                else if (id.target == studio::AutomationTarget::pedal)
                {
                    const auto effect = integer (item, "effect", 1, 1000, error);
                    const auto param = text (item, "param", error);
                    if (error.isNotEmpty())
                        return error;
                    if (! effect || *effect > chain.size())
                        return u ("«effect» es la posición del pedal en la cadena (1 = el primero); esta tiene ") + juce::String (chain.size()) + ".";
                    id.item = chain.getSlot (*effect - 1)->getUid();
                    id.param = param->toStdString();
                }
                const auto info = p.engine.describeAutomation (index, id);
                if (! info)
                    return u ("El pedal «") + chain.getSlot (integer (item, "effect", 1, 1000, error).value_or (1) - 1)->getName() + u ("» no tiene el mando «") + str (id.param) + u ("».");

                const auto points = item.getProperty ("points", juce::var());
                if (points.isArray())
                {
                    std::vector<studio::AutomationPoint> list;
                    std::vector<std::int64_t> autoBends;
                    if (error = parsePoints (p, points, *info, std::nullopt, list, autoBends); error.isNotEmpty())
                        return error;
                    bendCurves (list, autoBends, isGain (id));
                    const bool existed = p.engine.findAutomation (index, id) != nullptr;
                    if ((! list.empty() || existed) && ! p.engine.setAutomationPoints (index, id, std::move (list), u ("Automatización")))
                        return u ("No se pudo poner la automatización.");
                }
                else if (! enabled)
                {
                    return u ("Cada curva necesita «points» ([] la quita).");
                }
                if (enabled)
                    p.engine.setAutomationEnabled (index, id, *enabled);
                ++changed;
            }
            return {};
        }

        /** Avisa de las curvas que se han quitado con su pedal al cambiar la cadena. */
        void reportLostCurves (Project& p, juce::DynamicObject& o, const juce::StringArray& lost)
        {
            if (lost.isEmpty())
                return;
            juce::Array<juce::var> names;
            for (const auto& name : lost)
                names.add (name);
            o.setProperty ("removed_automation", names);
            p.session.notices.add (u ("La cadena nueva no tiene los pedales de estas curvas de automatización, así que se han quitado: ") + lost.joinIntoString (", ")
                                   + u (". Las de los pedales que siguen en la cadena se conservan."));
        }

        using Curve = std::pair<int, studio::AutomationId>;

        /** A qué pistas afecta «automation» en copy_bars y clear_bars: sin «tracks», también al máster. */
        std::vector<int> curveTargets (const Project&, const juce::var& args, std::vector<int> tracks)
        {
            if (! args.hasProperty ("tracks"))
                tracks.push_back (studio::StudioEngine::masterIndex);
            return tracks;
        }

        /** Curvas que hacen algo en [from, to): tienen puntos ahí o lo cruzan moviéndose. */
        std::vector<Curve> automatedIn (const Project& p, const std::vector<int>& targets, std::int64_t from, std::int64_t to)
        {
            std::vector<Curve> out;
            for (const int index : targets)
                for (const auto& lane : p.engine.getAutomation (index))
                    if (! lane.points.empty() && lane.points.front().position < to
                        && (lane.points.back().position >= from || lane.points.size() > 1 || lane.points.front().position >= from))
                        out.emplace_back (index, lane.id);
            return out;
        }

        /** Pista de una herramienta de automatización: "master", número o nombre. */
        std::optional<int> automationTrackArg (const Project& p, const juce::var& args, juce::String& error)
        {
            const auto value = args.getProperty ("track", {});
            if (value.isString() && value.toString().trim().equalsIgnoreCase ("master"))
                return studio::StudioEngine::masterIndex;
            const int index = trackIndex (p.engine, args, "track", error);
            return index < 0 ? std::nullopt : std::optional (index);
        }

        /** El mando de "parameter" en esa pista. */
        std::optional<studio::AutomationId> parameterArg (const Project& p, int index, const juce::String& written, juce::String& error)
        {
            const auto name = written.trim();
            const bool master = index == studio::StudioEngine::masterIndex;
            studio::AutomationId id;
            if (name.startsWithIgnoreCase ("send:"))
            {
                auto holder = obj();
                const auto bus = name.fromFirstOccurrenceOf (":", false, false).trim();
                holder->setProperty ("bus", bus.containsOnly ("0123456789") && bus.isNotEmpty() ? juce::var (bus.getIntValue()) : juce::var (bus));
                const int found = master ? -1 : trackIndex (p.engine, juce::var (holder.get()), "bus", error);
                if (master)
                    error = u ("El máster no tiene envíos.");
                if (found < 0)
                    return std::nullopt;
                id.target = studio::AutomationTarget::send;
                id.item = p.engine.getTrack (found).id;
                if (p.engine.findSend (index, id.item) == nullptr)
                {
                    error = u ("La pista no tiene ningún envío a ese bus: ponlo antes con «sends».");
                    return std::nullopt;
                }
                return id;
            }
            if (! name.containsChar ('.'))
            {
                if (studio::automationFromKey (name.toLowerCase().toStdString(), id.target)
                    && (id.target == studio::AutomationTarget::volume
                        || (! master && (id.target == studio::AutomationTarget::pan || id.target == studio::AutomationTarget::mute))))
                    return id;
                error = master ? u ("En el máster, «parameter» es volume o un pedal, p. ej. \"peq.lpFreq\".")
                               : u ("«parameter» es volume, pan, mute, \"send:Nombre del bus\" o un pedal, p. ej. \"peq.lpFreq\".");
                return std::nullopt;
            }
            auto& chain = chainAt (p, index);
            const auto pedal = name.upToFirstOccurrenceOf (".", false, false).trim(), param = name.fromFirstOccurrenceOf (".", false, false).trim();
            id.target = studio::AutomationTarget::pedal;
            id.param = param.toStdString();
            fx::ChainSlot* slot = nullptr;
            if (pedal.isNotEmpty() && pedal.containsOnly ("0123456789"))
            {
                if (const int position = pedal.getIntValue(); position >= 1 && position <= chain.size())
                    slot = chain.getSlot (position - 1);
            }
            else
            {
                int matches = 0;
                for (int i = 0; i < chain.size(); ++i)
                    if (auto* builtin = dynamic_cast<fx::BuiltinSlot*> (chain.getSlot (i));
                        builtin != nullptr && pedal.equalsIgnoreCase (builtin->getEffect().descriptor().id))
                    {
                        slot = builtin;
                        ++matches;
                    }
                if (matches > 1)
                {
                    error = u ("Hay varios pedales «") + pedal + u ("» en la cadena: usa su posición, p. ej. \"2.") + param + "\".";
                    return std::nullopt;
                }
            }
            if (slot == nullptr)
            {
                juce::StringArray have;
                for (int i = 0; i < chain.size(); ++i)
                    have.add (juce::String (i + 1) + " " + chain.getSlot (i)->getName());
                error = u ("No hay ningún pedal «") + pedal + u ("» en la cadena (") + (have.isEmpty() ? u ("está vacía") : have.joinIntoString (", ")) + ").";
                return std::nullopt;
            }
            id.item = slot->getUid();
            if (! p.engine.describeAutomation (index, id))
            {
                error = u ("El pedal «") + slot->getName() + u ("» no tiene el mando «") + param + u ("».");
                return std::nullopt;
            }
            return id;
        }

        ToolOutcome writeAutomationTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "parameter", "bar", "points" });
            const auto parameter = text (args, "parameter", error);
            if (error.isNotEmpty())
                return fail (error);
            const auto points = args.getProperty ("points", {});
            if (! points.isArray() || points.getArray()->isEmpty())
                return fail (u ("«points» es una lista de {\"start\": pulsos desde el compás inicial, \"value\": -10, \"shape\": \"line\"}. Para quitar puntos, clear_automation."));
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            const auto index = automationTrackArg (*p, args, error);
            if (! index)
                return fail (error);
            const auto id = parameterArg (*p, *index, *parameter, error);
            const auto origin = id ? startBeat (*p, args, error) : std::nullopt;
            if (! origin)
                return fail (error);
            const auto info = p->engine.describeAutomation (*index, *id);
            if (! info)
                return fail (u ("Ese mando no se puede automatizar."));
            std::vector<studio::AutomationPoint> written;
            std::vector<std::int64_t> autoBends;
            if (error = parsePoints (*p, points, *info, origin, written, autoBends); error.isNotEmpty())
                return fail (error);

            // Se sustituye lo que hubiera entre el primer punto y el último; los de antes y los de después siguen
            const auto first = written.front().position, last = written.back().position;
            std::vector<studio::AutomationPoint> all;
            if (const auto* lane = p->engine.findAutomation (*index, *id))
                std::copy_if (lane->points.begin(), lane->points.end(), std::back_inserter (all),
                              [first, last] (const auto& q) { return q.position < first || q.position > last; });
            all.insert (all.end(), written.begin(), written.end());
            std::sort (all.begin(), all.end(), [] (const auto& a, const auto& b) { return a.position < b.position; });
            bendCurves (all, autoBends, isGain (*id));
            if (! p->engine.setAutomationPoints (*index, *id, std::move (all), u ("Escribir automatización")))
                return fail (u ("No se pudo poner la automatización."));
            const auto* lane = p->engine.findAutomation (*index, *id);
            auto o = obj();
            o->setProperty ("track", *index == studio::StudioEngine::masterIndex ? juce::var ("master") : juce::var (*index + 1));
            o->setProperty ("parameter", parameterName (*p, *index, *id));
            o->setProperty ("name", info->name);
            o->setProperty ("points_written", static_cast<int> (written.size()));
            o->setProperty ("points_total", static_cast<int> (lane->points.size()));
            bool truncated = false;
            o->setProperty ("points", pointsVar (*p, *lane, first, last + 1, truncated));
            if (! lane->enabled)
                p->session.notices.add (u ("Esa curva está apagada: se enciende con set_track o set_master (automation, enabled: true) o en el programa."));
            return finish (*p, o, juce::String (written.size()) + u (" puntos en «") + info->name + u ("»"));
        }

        ToolOutcome readAutomationTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "parameter", "from_bar", "bars" });
            const auto parameter = text (args, "parameter", error, false);
            const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
            const auto bars = integer (args, "bars", 1, maxBar, error);
            if (error.isNotEmpty())
                return fail (error);
            if (parameter && ! args.hasProperty ("track"))
                return fail (u ("«parameter» necesita «track»."));
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, false, error);
            if (! p)
                return fail (error);
            std::vector<int> targets;
            std::optional<studio::AutomationId> only;
            if (args.hasProperty ("track"))
            {
                const auto index = automationTrackArg (*p, args, error);
                if (! index)
                    return fail (error);
                targets.push_back (*index);
                if (parameter && ! (only = parameterArg (*p, *index, *parameter, error)))
                    return fail (error);
            }
            else
            {
                for (int i = 0; i < p->engine.getNumTracks(); ++i)
                    targets.push_back (i);
                targets.push_back (studio::StudioEngine::masterIndex);
            }
            const auto from = p->toSamples (p->barToBeat (fromBar.value_or (1)));
            const auto to = bars ? p->toSamples (p->barToBeat (fromBar.value_or (1) + *bars)) : std::numeric_limits<std::int64_t>::max();
            juce::Array<juce::var> curves;
            for (const int index : targets)
                for (const auto& lane : p->engine.getAutomation (index))
                {
                    if (only && ! (lane.id == *only))
                        continue;
                    auto data = laneVar (*p, index, lane, from, to);
                    auto* o = data.getDynamicObject();
                    o->setProperty ("track", index == studio::StudioEngine::masterIndex ? juce::var ("master") : juce::var (index + 1));
                    if (const auto info = p->engine.describeAutomation (index, lane.id))
                        o->setProperty ("name", info->name);
                    if (! lane.points.empty() && (fromBar || bars))
                    {
                        // Lo que vale al entrar y al salir del tramo, aunque no haya puntos dentro
                        const auto valueAt = [&lane] (std::int64_t at)
                        {
                            const float v = studio::automationValueAt (lane.points, lane.shape, at);
                            return isGain (lane.id) ? num (std::max (-60.0, toDb (v)), 1) : num (v, 3);
                        };
                        o->setProperty ("value_at_start", valueAt (from));
                        if (bars)
                            o->setProperty ("value_at_end", valueAt (to));
                    }
                    curves.add (data);
                }
            auto o = obj();
            o->setProperty ("curves", curves);
            return ok (o, juce::String (curves.size()) + u (" curvas de automatización"));
        }

        ToolOutcome clearAutomationTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "parameter", "from_bar", "bars" });
            const auto parameter = text (args, "parameter", error, false);
            const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
            const auto bars = integer (args, "bars", 1, maxBar, error);
            if (error.isNotEmpty())
                return fail (error);
            if (bars && ! fromBar)
                return fail (u ("Indica también «from_bar»."));
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            const auto index = automationTrackArg (*p, args, error);
            if (! index)
                return fail (error);
            std::optional<studio::AutomationId> only;
            if (parameter && ! (only = parameterArg (*p, *index, *parameter, error)))
                return fail (error);
            std::vector<studio::AutomationId> ids;
            for (const auto& lane : p->engine.getAutomation (*index))
                if (! only || lane.id == *only)
                    ids.push_back (lane.id);
            const auto from = p->toSamples (p->barToBeat (fromBar.value_or (1)));
            const auto to = bars ? p->toSamples (p->barToBeat (*fromBar + *bars)) : std::numeric_limits<std::int64_t>::max();
            int points = 0, curves = 0;
            for (const auto& id : ids)
            {
                const auto* lane = p->engine.findAutomation (*index, id);
                auto kept = lane->points;
                if (! bars)
                    std::erase_if (kept, [from] (const auto& q) { return q.position >= from; });       // hasta el final: se queda donde estaba
                else
                    studio::eraseAutomationRange (kept, lane->shape, from, to);
                const auto removed = std::count_if (lane->points.begin(), lane->points.end(), [from, to] (const auto& q) { return q.position >= from && q.position < to; });
                if (removed == 0)
                    continue;
                points += static_cast<int> (removed);
                ++curves;
                p->engine.setAutomationPoints (*index, id, std::move (kept), u ("Borrar automatización"));
            }
            auto o = obj();
            o->setProperty ("track", *index == studio::StudioEngine::masterIndex ? juce::var ("master") : juce::var (*index + 1));
            o->setProperty ("curves_changed", curves);
            o->setProperty ("points_removed", points);
            o->setProperty ("curves_left", static_cast<int> (p->engine.getAutomation (*index).size()));
            return finish (*p, o, points > 0 ? juce::String (points) + u (" puntos de automatización quitados") : u ("No había automatización que quitar"));
        }

        /** "output" y "sends" de set_track. */
        juce::String applyRouting (Project& p, int index, const juce::var& args, juce::StringArray& changed)
        {
            juce::String error;
            auto busFor = [&] (const juce::var& holder, const char* key) -> int
            {
                const int bus = trackIndex (p.engine, holder, key, error);
                if (bus < 0)
                    return 0;
                if (! p.engine.getTrack (bus).isBus())
                    error = u ("La pista «") + p.engine.getTrack (bus).name + u ("» no es un bus (créalo con add_track type=bus).");
                else if (p.engine.routeWouldLoop (index, p.engine.getTrack (bus).id))
                    error = u ("Ese bus ya depende de esta pista: se cerraría un círculo.");
                return error.isEmpty() ? p.engine.getTrack (bus).id : 0;
            };
            if (args.hasProperty ("output"))
            {
                const auto value = args.getProperty ("output", {});
                int bus = 0;
                if (! (value.isString() && value.toString().equalsIgnoreCase ("master")))
                    if (bus = busFor (args, "output"); error.isNotEmpty())
                        return error;
                if (! p.engine.setTrackOutput (index, bus))
                    return u ("No se pudo cambiar la salida.");
                changed.add (u ("salida"));
            }
            if (args.hasProperty ("sends"))
            {
                const auto value = args.getProperty ("sends", {});
                if (! value.isArray() || value.getArray()->size() > studio::StudioEngine::maxSends)
                    return u ("«sends» es una lista (hasta ") + juce::String (studio::StudioEngine::maxSends) + u (") de {\"bus\": nombre, \"level_db\": -6}.");
                struct Wanted { int bus; double level; bool pre; };
                std::vector<Wanted> wanted;
                for (const auto& item : *value.getArray())
                {
                    if (error = unknownArguments (item, { "bus", "level_db", "pre_fader" }); error.isNotEmpty())
                        return error;
                    const int bus = busFor (item, "bus");
                    const auto level = number (item, "level_db", -60.0, 3.5, error);
                    const auto pre = flag (item, "pre_fader", error);
                    if (error.isNotEmpty())
                        return error;
                    wanted.push_back ({ bus, level.value_or (-6.0), pre.value_or (false) });
                }
                std::vector<int> old;
                for (const auto& send : p.engine.getTrack (index).sends)
                    if (std::none_of (wanted.begin(), wanted.end(), [&send] (const Wanted& w) { return w.bus == send.busId; }))
                        old.push_back (send.busId);
                for (const int bus : old)
                    p.engine.removeSend (index, bus);
                for (const auto& w : wanted)
                {
                    if (p.engine.addSend (index, w.bus) < 0)
                        return u ("No se pudo añadir el envío.");
                    p.engine.setSendPreFader (index, w.bus, w.pre);
                    p.engine.findSend (index, w.bus)->controls->level.store (fromDb (w.level));
                }
                changed.add (u ("envíos"));
            }
            return {};
        }

        void addTempoChanges (juce::DynamicObject& o, const Project& p)
        {
            juce::Array<juce::var> list;
            for (const auto& c : p.map().getChanges())
            {
                auto item = obj();
                item->setProperty ("bar", c.bar);
                item->setProperty ("tempo", num (c.bpm, 3));
                item->setProperty ("beats_per_bar", c.beatsPerBar);
                list.add (juce::var (item.get()));
            }
            if (! list.isEmpty())
                o.setProperty ("tempo_changes", list);
        }

        /** Un estilo (acordes, bajo, batería) se escribe con un solo compás: el tramo no puede cruzar un cambio. */
        juce::String meterProblem (const Project& p, double start, double lengthBeats)
        {
            const int beats = p.beatsPerBarAt (start);
            const double end = start + lengthBeats - 1.0e-6;
            for (const auto& c : p.map().getChanges())
                if (const double at = p.map().beatOfBar (c.bar); at > start + 1.0e-6 && at < end && c.beatsPerBar != beats)
                    return u ("El tramo cruza el cambio de compás del compás ") + juce::String (c.bar) + u (": escríbelo en dos veces, una a cada lado.");
            return {};
        }

        // --- Descripción del proyecto ---------------------------------------------------------------------
        juce::var trackVar (const Project& p, int index)
        {
            const auto& t = p.engine.getTrack (index);
            auto o = obj();
            o->setProperty ("track", index + 1);
            o->setProperty ("name", t.name);
            o->setProperty ("type", trackType (p.engine, index));
            if (isMidiTrack (p.engine, index))
                o->setProperty ("instrument", instrumentVar (p.engine, index));
            o->setProperty ("volume_db", num (toDb (t.controls->volume.load()), 1));
            o->setProperty ("pan", num (t.controls->pan.load(), 2));
            o->setProperty ("mute", t.controls->mute.load());
            o->setProperty ("solo", t.controls->solo.load());
            o->setProperty ("effects", chainVar (*t.chain, &p.engine));
            if (const int bus = p.engine.trackIndexForId (t.outputBus); t.outputBus != 0 && bus >= 0)
                o->setProperty ("output", p.engine.getTrack (bus).name);
            juce::Array<juce::var> sends;
            for (const auto& send : t.sends)
                if (const int bus = p.engine.trackIndexForId (send.busId); bus >= 0)
                {
                    auto item = obj();
                    item->setProperty ("bus", p.engine.getTrack (bus).name);
                    item->setProperty ("level_db", num (toDb (send.controls->level.load()), 1));
                    item->setProperty ("pre_fader", send.controls->preFader.load());
                    sends.add (juce::var (item.get()));
                }
            if (! sends.isEmpty())
                o->setProperty ("sends", sends);
            if (! t.automation.empty())
                o->setProperty ("automation", automationVar (p, index));
            if (t.isFrozen())
                o->setProperty ("frozen", true);

            juce::Array<juce::var> clips;
            int notes = 0;
            for (const auto& tc : t.clips)
            {
                const auto data = p.engine.getClip (tc.clipId);
                if (data == nullptr)
                    continue;
                auto c = obj();
                c->setProperty ("from_bar", num (p.toBar (p.toBeats (tc.start)), 3));
                c->setProperty ("bars", num (p.toBar (p.toBeats (tc.end())) - p.toBar (p.toBeats (tc.start)), 3));
                if (data->isMidi())
                {
                    int count = 0;
                    const double from = static_cast<double> (tc.offset) / data->sampleRate;
                    const double to = static_cast<double> (tc.offset + tc.length) / data->sampleRate;
                    for (const auto& n : data->midi->notes)
                        count += (n.start >= from && n.start < to) ? 1 : 0;
                    c->setProperty ("notes", count);
                }
                else
                {
                    c->setProperty ("audio_file", data->file.getFileName());
                }
                clips.add (juce::var (c.get()));
            }
            if (isMidiTrack (p.engine, index))
                notes = static_cast<int> (soundingNotes (p, index, 0.0, p.barToBeat (maxBar + 1)).size());
            o->setProperty ("clips", clips);
            if (isMidiTrack (p.engine, index))
                o->setProperty ("notes_sounding", notes);
            return juce::var (o.get());
        }

        juce::var songInfoVar (const SongInfo& info)
        {
            auto o = obj();
            o->setProperty ("title", info.title);
            o->setProperty ("artist", info.artist);
            o->setProperty ("key", info.key);
            o->setProperty ("notes", info.notes);
            o->setProperty ("lyrics", info.lyrics);
            return juce::var (o.get());
        }

        juce::var projectVar (const Project& p)
        {
            auto o = obj();
            o->setProperty ("project", p.folder.getFullPathName());
            o->setProperty ("tempo", num (p.tempo(), 3));
            o->setProperty ("beats_per_bar", p.beatsPerBar());
            const auto length = p.engine.getProjectLength();
            o->setProperty ("length_bars", num (p.toBar (p.toBeats (length)) - 1.0, 3));
            addTempoChanges (*o, p);
            o->setProperty ("length_seconds", num (static_cast<double> (length) / engineRate, 2));
            o->setProperty ("master_volume_db", num (toDb (p.engine.getMasterVolume()), 1));
            o->setProperty ("master_effects", chainVar (p.engine.getMasterChain(), nullptr));
            if (! p.engine.getAutomation (studio::StudioEngine::masterIndex).empty())
                o->setProperty ("master_automation", automationVar (p, studio::StudioEngine::masterIndex));
            o->setProperty ("song", songInfoVar (readSongInfo (p.folder)));
            juce::Array<juce::var> tracks;
            for (int i = 0; i < p.engine.getNumTracks(); ++i)
                tracks.add (trackVar (p, i));
            o->setProperty ("tracks", tracks);
            return juce::var (o.get());
        }

        /** Cambia el mapa de tempo: las notas, las curvas y el bucle siguen en sus compases. */
        juce::String changeTempo (Project& p, const studio::TempoMap& map)
        {
            if (map == p.map())
                return {};
            for (int i = 0; i < p.engine.getNumTracks(); ++i)
                for (const auto& tc : p.engine.getTrack (i).clips)
                    if (const auto data = p.engine.getClip (tc.clipId); data != nullptr && ! data->isMidi())
                        return u ("La pista ") + juce::String (i + 1)
                               + u (" tiene audio grabado o importado: cambiar el tempo lo descolocaría. Cámbialo antes de importar audio.");
            const bool follows = p.engine.getMidiFollowsTempo();
            p.engine.setMidiFollowsTempo (true);
            const auto error = p.engine.setTempoMap (map, u ("Cambiar tempo"));
            p.engine.setMidiFollowsTempo (follows);
            return error;
        }

        /** "tempo_changes": [{bar, tempo, beats_per_bar}]. Sin beats_per_bar, sigue el compás que hubiera. */
        juce::String parseTempoChanges (const juce::var& value, int beatsPerBar, std::vector<studio::TempoChange>& out)
        {
            const auto shape = u ("«tempo_changes» es una lista de {\"bar\": 9, \"tempo\": 90, \"beats_per_bar\": 3} ([] los quita todos).");
            if (! value.isArray() || value.getArray()->size() > studio::TempoMap::maxChanges)
                return shape;
            for (const auto& item : *value.getArray())
            {
                if (! item.isObject())
                    return shape;
                juce::String error = unknownArguments (item, { "bar", "tempo", "beats_per_bar" });
                const auto bar = integer (item, "bar", 2, maxBar, error);
                const auto tempo = number (item, "tempo", 30.0, 300.0, error);
                const auto beats = integer (item, "beats_per_bar", 1, 12, error);
                if (error.isNotEmpty())
                    return error;
                if (! bar || (! tempo && ! beats))
                    return shape;
                if (std::any_of (out.begin(), out.end(), [&bar] (const auto& c) { return c.bar == *bar; }))
                    return u ("Hay dos cambios de tempo en el compás ") + juce::String (*bar) + ".";
                out.push_back ({ *bar, tempo.value_or (0.0), beats.value_or (0) });
            }
            std::sort (out.begin(), out.end(), [] (const auto& a, const auto& b) { return a.bar < b.bar; });
            for (size_t i = 0; i < out.size(); ++i)
            {
                if (out[i].beatsPerBar == 0) out[i].beatsPerBar = i > 0 ? out[i - 1].beatsPerBar : beatsPerBar;
                if (out[i].bpm <= 0.0)       out[i].bpm = i > 0 ? out[i - 1].bpm : -1.0;      // -1: el del principio
            }
            return {};
        }

        // =================================================================================================
        // Herramientas
        // =================================================================================================
        ToolOutcome listInstruments (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "presets_of" });
            const auto presetsOf = text (args, "presets_of", error, false);
            if (error.isNotEmpty())
                return fail (error);
            const auto entries = libraryInstruments (ctx.libraryFile);
            auto o = obj();
            if (presetsOf)
            {
                const auto wanted = library::normaliseForSearch (presetsOf->toStdString());
                for (const auto& e : entries)
                    if (str (e.location) == *presetsOf || library::normaliseForSearch (e.name) == wanted)
                    {
                        auto instrument = loadLibraryInstrument (e, error);
                        if (instrument == nullptr)
                            return fail (u ("No se pudo cargar «") + str (e.name) + "»: " + error);
                        juce::Array<juce::var> presets;
                        const auto names = instrument->programNames();
                        for (int k = 0; k < names.size(); ++k)
                        {
                            auto p = obj();
                            p->setProperty ("preset", k);
                            p->setProperty ("name", names[k]);
                            presets.add (juce::var (p.get()));
                        }
                        o->setProperty ("name", str (e.name));
                        o->setProperty ("presets", presets);
                        return ok (o, juce::String (names.size()) + " presets en «" + str (e.name) + u ("»"));
                    }
                return fail (u ("No está «") + *presetsOf + u ("» en la biblioteca (list_instruments sin argumentos la lista)."));
            }

            juce::Array<juce::var> builtin;
            auto synth = obj();
            synth->setProperty ("source", "builtin");
            synth->setProperty ("name", u ("Sintetizador incluido"));
            synth->setProperty ("use", u ("Pistas midi: un sonido sencillo de sintetizador, siempre disponible."));
            builtin.add (juce::var (synth.get()));
            auto kit = obj();
            kit->setProperty ("source", "builtin");
            kit->setProperty ("name", u ("Batería incluida"));
            kit->setProperty ("use", u ("Pistas drums: kit acústico sintetizado con las notas General MIDI (36 bombo, 38 caja, 42 charles...)."));
            builtin.add (juce::var (kit.get()));
            o->setProperty ("builtin", builtin);

            juce::Array<juce::var> lib;
            bool hasSf2 = false;
            for (const auto& e : entries)
            {
                auto item = obj();
                item->setProperty ("source", "library");
                item->setProperty ("name", str (e.name));
                item->setProperty ("kind", e.kind == library::EntryKind::sf2 ? "sf2" : "sfz");
                item->setProperty ("location", str (e.location));
                if (! e.vendor.empty())
                    item->setProperty ("folder", str (e.vendor));
                lib.add (juce::var (item.get()));
                hasSf2 = hasSf2 || e.kind == library::EntryKind::sf2;
            }
            o->setProperty ("library", lib);
            if (hasSf2)
            {
                juce::Array<juce::var> gm;
                for (int i = 0; i < 128; ++i)
                    gm.add (juce::String (i) + ": " + gmPrograms[i]);
                o->setProperty ("gm_programs", gm);
            }
            else
            {
                o->setProperty ("hint", u ("Para sonidos realistas (piano, bajo, cuerdas, batería...), descarga «GeneralUser GS» en Biblioteca de contenido, "
                                           "dentro de AudioMasterTool. Luego usa {\"source\":\"library\",\"name\":\"GeneralUser GS\",\"gm_program\":N}."));
            }
            return ok (o, juce::String (entries.size()) + u (" instrumentos en la biblioteca y 2 incluidos"));
        }

        ToolOutcome listEffects (const juce::var& args)
        {
            if (auto error = unknownArguments (args, {}); error.isNotEmpty())
                return fail (error);
            auto o = obj();
            juce::Array<juce::var> pedals;
            for (const auto& d : dsp::fx::effectCatalog())
            {
                auto pedal = obj();
                pedal->setProperty ("id", juce::String (d.id));
                pedal->setProperty ("name", str (d.name));
                pedal->setProperty ("category", str (d.category));
                pedal->setProperty ("help", ui::effectHelp (d.id).upToFirstOccurrenceOf ("\n", false, false));
                juce::Array<juce::var> params;
                for (const auto& pi : d.params)
                {
                    auto param = obj();
                    param->setProperty ("id", juce::String (pi.id));
                    param->setProperty ("name", str (pi.name));
                    param->setProperty ("min", num (pi.min, 3));
                    param->setProperty ("max", num (pi.max, 3));
                    param->setProperty ("default", num (pi.defaultValue, 3));
                    if (std::char_traits<char>::length (pi.unit) > 0)
                        param->setProperty ("unit", str (pi.unit));
                    if (! pi.choices.empty())
                    {
                        juce::Array<juce::var> choices;
                        for (const auto* c : pi.choices)
                            choices.add (str (c));
                        param->setProperty ("choices", choices);
                    }
                    params.add (juce::var (param.get()));
                }
                pedal->setProperty ("params", params);
                pedals.add (juce::var (pedal.get()));
            }
            o->setProperty ("pedals", pedals);
            juce::Array<juce::var> presets;
            for (const auto& p : dsp::fx::factoryPresets())
            {
                auto preset = obj();
                preset->setProperty ("name", str (p.name));
                preset->setProperty ("category", str (p.category));
                if (! p.group.empty())
                    preset->setProperty ("group", str (p.group));
                if (! p.description.empty())
                    preset->setProperty ("description", readable (p.description));
                juce::Array<juce::var> chain;
                for (const auto& pedal : p.pedals)
                    chain.add (juce::String (pedal.effectId));
                preset->setProperty ("pedals", chain);
                presets.add (juce::var (preset.get()));
            }
            o->setProperty ("presets", presets);
            o->setProperty ("note", u ("Los mandos en % se escriben de 0 a 1; los de opciones, con su número (desde 0) o el texto de la opción."));
            return ok (o, juce::String (pedals.size()) + readable (" pedales y ") + juce::String (presets.size()) + " presets");
        }

        ToolOutcome listStyles (const juce::var& args)
        {
            if (auto error = unknownArguments (args, {}); error.isNotEmpty())
                return fail (error);
            auto o = obj();
            auto styleList = [] (const std::vector<compose::StyleInfo>& styles)
            {
                juce::Array<juce::var> list;
                for (const auto& s : styles)
                {
                    auto item = obj();
                    item->setProperty ("id", juce::String (s.id));
                    item->setProperty ("description", readable (s.description));
                    list.add (juce::var (item.get()));
                }
                return list;
            };
            o->setProperty ("chord_styles", styleList (compose::chordStyles()));
            o->setProperty ("bass_styles", styleList (compose::bassStyles()));
            juce::Array<juce::var> rhythms;
            for (const auto& r : drums::rhythmPresets())
            {
                auto item = obj();
                item->setProperty ("name", str (r.name));
                item->setProperty ("style", str (r.style));
                item->setProperty ("tempo", num (r.tempo, 0));
                item->setProperty ("beats_per_bar", r.shape.beatsPerBar);
                item->setProperty ("steps_per_beat", r.shape.stepsPerBeat);
                item->setProperty ("bars", r.shape.bars);
                if (r.shape.swing > 50)
                    item->setProperty ("swing", r.shape.swing);
                rhythms.add (juce::var (item.get()));
            }
            o->setProperty ("drum_rhythms", rhythms);
            juce::Array<juce::var> names;
            for (const auto& d : compose::drumNames())
                names.add (juce::String (d.name) + " / " + str (d.spanish) + " = " + juce::String (d.note));
            o->setProperty ("drum_names", names);
            o->setProperty ("drum_pattern_syntax", u ("Una línea por instrumento con un carácter por paso: x normal, X acento, o suave, . nada "
                                                      "(espacios y | se ignoran). Pasos por compás = beats_per_bar × steps_per_beat."));
            o->setProperty ("progression_syntax", u ("\"Am F C G\" = un acorde por compás; \"Am | F G | C\" = barras de compás; \"Am:2 F:2\" = pulsos; "
                                                     "% repite el anterior; N.C. = silencio. Cifrado inglés (Am7, F#m7b5, Bb/D) o español (Lam, Sol7, Do/Mi)."));
            return ok (o, u ("Estilos de acompañamiento, bajo y batería"));
        }

        ToolOutcome createProject (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "tempo", "beats_per_bar", "title", "artist", "key" });
            const auto path = text (args, "project", error);
            const auto tempo = number (args, "tempo", 30.0, 300.0, error);
            const auto bpb = integer (args, "beats_per_bar", 1, 12, error);
            const auto title = text (args, "title", error, false);
            const auto artist = text (args, "artist", error, false);
            const auto key = text (args, "key", error, false);
            if (error.isNotEmpty())
                return fail (error);
            if (key && ! parseKey (*key))
                return fail (u ("No se entiende la tonalidad «") + *key + u ("» (por ejemplo \"Am\", \"C\", \"F# minor\", \"Sol mayor\")."));
            juce::File folder;
            if (error = checkProjectFolder (ctx, *path, true, folder); error.isNotEmpty())
                return fail (error);
            if (! folder.getParentDirectory().isDirectory())
                return fail (u ("No existe la carpeta donde crear el proyecto: ") + folder.getParentDirectory().getFullPathName());
            if (folder.exists())
                return fail (u ("Ya existe «") + folder.getFullPathName() + u ("»: elige un nombre de carpeta nuevo."));

            SessionHolder holder (ctx);
            if (error = holder.impl().create (folder, tempo.value_or (100.0), bpb.value_or (4)); error.isNotEmpty())
                return fail (error);
            SongInfo info;
            info.title = title.value_or (folder.getFileName());
            info.artist = artist.value_or (juce::String());
            info.key = key.value_or (juce::String());
            if (error = writeSongInfo (folder, info); error.isNotEmpty())
                return fail (error);
            Project p { holder.impl(), *holder.impl().engine, folder };
            auto o = obj();
            o->setProperty ("project", folder.getFullPathName());
            o->setProperty ("tempo", num (p.tempo(), 3));
            o->setProperty ("beats_per_bar", p.beatsPerBar());
            o->setProperty ("next", u ("Añade pistas con add_track y escribe con write_chords, write_bass, write_drums o write_notes."));
            return ok (o, u ("Proyecto creado en «") + folder.getFullPathName() + u ("»"));
        }

        ToolOutcome getProject (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project" });
            if (error.isNotEmpty())
                return fail (error);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, false, error);
            if (! p)
                return fail (error);
            auto data = projectVar (*p);
            auto* o = data.getDynamicObject();
            if (! p->session.notices.isEmpty())
            {
                juce::Array<juce::var> warnings;
                for (const auto& w : p->session.notices)
                    warnings.add (w);
                o->setProperty ("warnings", warnings);
                p->session.notices.clear();
            }
            return { false, data, juce::String (p->engine.getNumTracks()) + " pistas, " + juce::String (p->tempo(), 1) + " BPM" };
        }

        ToolOutcome setProject (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "tempo", "beats_per_bar", "tempo_changes", "master_volume_db", "title", "artist", "key", "notes", "lyrics" });
            const auto tempo = number (args, "tempo", 30.0, 300.0, error);
            const auto bpb = integer (args, "beats_per_bar", 1, 12, error);
            const auto master = number (args, "master_volume_db", -60.0, 3.5, error);
            const auto title = text (args, "title", error, false);
            const auto artist = text (args, "artist", error, false);
            const auto key = text (args, "key", error, false);
            const auto notes = text (args, "notes", error, false);
            const auto lyricsValue = args.getProperty ("lyrics", juce::var());
            if (error.isNotEmpty())
                return fail (error);
            if (! (lyricsValue.isVoid() || lyricsValue.isUndefined()) && (! lyricsValue.isString() || lyricsValue.toString().length() > 40000))
                return fail (u ("«lyrics» tiene que ser un texto de hasta 40 000 caracteres."));
            if (key && key->isNotEmpty() && ! parseKey (*key))
                return fail (u ("No se entiende la tonalidad «") + *key + "».");
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            juce::StringArray changed;
            if (tempo || bpb || args.hasProperty ("tempo_changes"))
            {
                const double firstTempo = tempo.value_or (p->tempo());
                const int firstBeats = bpb.value_or (p->beatsPerBar());
                auto changes = p->map().getChanges();
                if (args.hasProperty ("tempo_changes"))
                {
                    changes.clear();
                    if (error = parseTempoChanges (args.getProperty ("tempo_changes", {}), firstBeats, changes); error.isNotEmpty())
                        return fail (error);
                    for (auto& c : changes)
                        if (c.bpm <= 0.0)
                            c.bpm = firstTempo;
                }
                if (error = changeTempo (*p, studio::TempoMap (firstTempo, firstBeats, std::move (changes))); error.isNotEmpty())
                    return fail (error);
                if (tempo)
                    changed.add (u ("tempo"));
                if (bpb)
                    changed.add (u ("compás"));
                if (args.hasProperty ("tempo_changes"))
                    changed.add (u ("cambios de tempo"));
            }
            if (master)
            {
                p->engine.setMasterVolume (fromDb (*master));
                p->engine.markDirty();
                changed.add (u ("volumen general"));
            }
            if (title || artist || key || notes || lyricsValue.isString())
            {
                auto info = readSongInfo (p->folder);
                if (title)  info.title = *title;
                if (artist) info.artist = *artist;
                if (key)    info.key = *key;
                if (notes)  info.notes = *notes;
                if (lyricsValue.isString()) info.lyrics = lyricsValue.toString();
                if (error = writeSongInfo (p->folder, info); error.isNotEmpty())
                    return fail (error);
                changed.add (u ("datos de la canción"));
            }
            if (changed.isEmpty())
                return fail (u ("No hay nada que cambiar."));
            auto o = obj();
            o->setProperty ("tempo", num (p->tempo(), 3));
            o->setProperty ("beats_per_bar", p->beatsPerBar());
            addTempoChanges (*o, *p);
            o->setProperty ("master_volume_db", num (toDb (p->engine.getMasterVolume()), 1));
            juce::Array<juce::var> list;
            for (const auto& c : changed)
                list.add (c);
            o->setProperty ("changed", list);
            return finish (*p, o, u ("Cambiado: ") + changed.joinIntoString (", "));
        }

        ToolOutcome addTrack (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "name", "type", "instrument", "volume_db", "pan" });
            const auto name = text (args, "name", error);
            const auto type = text (args, "type", error, false);
            const auto volume = number (args, "volume_db", -60.0, 3.5, error);
            const auto pan = number (args, "pan", -1.0, 1.0, error);
            if (error.isNotEmpty())
                return fail (error);
            const auto kind = type.value_or ("midi");
            if (kind != "midi" && kind != "drums" && kind != "audio" && kind != "bus")
                return fail (u ("«type» tiene que ser midi, drums, audio o bus."));
            if (name->trim().isEmpty() || name->length() > 60)
                return fail (u ("El nombre de la pista tiene que tener de 1 a 60 caracteres."));
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            if (p->engine.getNumTracks() >= studio::StudioEngine::maxTracks)
                return fail (u ("El proyecto ya tiene el máximo de pistas (") + juce::String (studio::StudioEngine::maxTracks) + ").");

            const bool midi = kind == "midi" || kind == "drums";
            const int index = p->engine.addTrack (name->trim(), midi ? studio::TrackSource::midi : kind == "bus" ? studio::TrackSource::bus : studio::TrackSource::input, 0, false);
            if (index < 0)
                return fail (u ("No se pudo crear la pista."));
            juce::String chosen;
            if (midi)
            {
                const auto spec = args.getProperty ("instrument", juce::var());
                auto defaultSpec = obj();
                defaultSpec->setProperty ("source", "builtin");
                error = applyInstrument (*p, index, (spec.isVoid() || spec.isUndefined()) ? juce::var (defaultSpec.get()) : spec, kind == "drums", ctx, chosen);
                if (error.isNotEmpty())
                {
                    p->engine.removeTrack (index);
                    return fail (error);
                }
            }
            else if (args.hasProperty ("instrument"))
            {
                p->engine.removeTrack (index);
                return fail (u ("Las pistas de audio y los buses no llevan instrumento."));
            }
            if (volume)
                p->engine.getControls (index).volume.store (fromDb (*volume));
            if (pan)
                p->engine.getControls (index).pan.store (static_cast<float> (*pan));
            p->engine.markDirty();
            auto o = obj();
            o->setProperty ("track", index + 1);
            o->setProperty ("name", p->engine.getTrack (index).name);
            o->setProperty ("type", kind);
            if (midi)
                o->setProperty ("instrument", instrumentVar (p->engine, index));
            return finish (*p, o, u ("Pista ") + juce::String (index + 1) + u (" «") + name->trim() + u ("»")
                                      + (chosen.isNotEmpty() ? u (" con ") + chosen : juce::String()));
        }

        ToolOutcome setTrack (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "name", "volume_db", "pan", "mute", "solo", "instrument",
                                                           "effects_preset", "effects", "output", "sends", "automation" });
            const auto name = text (args, "name", error, false);
            const auto volume = number (args, "volume_db", -60.0, 3.5, error);
            const auto pan = number (args, "pan", -1.0, 1.0, error);
            const auto mute = flag (args, "mute", error);
            const auto solo = flag (args, "solo", error);
            if (error.isNotEmpty())
                return fail (error);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            const int index = trackIndex (p->engine, args, "track", error);
            if (index < 0)
                return fail (error);
            juce::String effectsDescription;
            auto chain = chainXml (p->engine, index, args, "effects_preset", "effects", error, effectsDescription);
            if (error.isNotEmpty())
                return fail (error);
            if ((chain != nullptr || args.hasProperty ("instrument")) && p->engine.getTrack (index).isFrozen())
                return fail (p->engine.clipsLocked (index));

            juce::StringArray changed;
            if (name)
            {
                if (name->trim().isEmpty() || name->length() > 60)
                    return fail (u ("El nombre de la pista tiene que tener de 1 a 60 caracteres."));
                p->engine.setTrackName (index, name->trim());
                changed.add (u ("nombre"));
            }
            if (args.hasProperty ("instrument"))
            {
                if (! isMidiTrack (p->engine, index))
                    return fail (u ("Solo las pistas midi y drums llevan instrumento."));
                juce::String chosen;
                if (error = applyInstrument (*p, index, args.getProperty ("instrument", {}), p->engine.isDrumTrack (index), ctx, chosen); error.isNotEmpty())
                    return fail (error);
                changed.add (u ("instrumento: ") + chosen);
            }
            auto& controls = p->engine.getControls (index);
            if (volume) { controls.volume.store (fromDb (*volume)); changed.add (u ("volumen")); }
            if (pan)    { controls.pan.store (static_cast<float> (*pan)); changed.add (u ("panorama")); }
            if (mute)   { controls.mute.store (*mute); changed.add (*mute ? u ("silenciada") : u ("sin silenciar")); }
            if (solo)   { controls.solo.store (*solo); changed.add (*solo ? u ("solo") : u ("sin solo")); }
            juce::StringArray lostCurves;
            if (chain != nullptr)
            {
                lostCurves = p->engine.loadChainPreset (index, *chain);
                changed.add (u ("efectos: ") + effectsDescription);
            }
            if (error = applyRouting (*p, index, args, changed); error.isNotEmpty())
                return p->discard (error);
            if (args.hasProperty ("automation"))
            {
                int curves = 0;
                if (error = applyAutomation (*p, index, args.getProperty ("automation", {}), curves); error.isNotEmpty())
                    return p->discard (error);
                if (curves > 0)
                    changed.add (u ("automatización"));
            }
            if (changed.isEmpty())
                return fail (u ("No hay nada que cambiar."));
            p->engine.markDirty();
            auto data = trackVar (*p, index);
            auto o = juce::DynamicObject::Ptr (data.getDynamicObject());
            reportLostCurves (*p, *o, lostCurves);
            return finish (*p, o, u ("Pista ") + juce::String (index + 1) + ": " + changed.joinIntoString (", "));
        }

        ToolOutcome removeTrack (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track" });
            if (error.isNotEmpty())
                return fail (error);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            const int index = trackIndex (p->engine, args, "track", error);
            if (index < 0)
                return fail (error);
            const auto name = p->engine.getTrack (index).name;
            p->engine.removeTrack (index);
            auto o = obj();
            o->setProperty ("removed", name);
            o->setProperty ("tracks_left", p->engine.getNumTracks());
            return finish (*p, o, u ("Pista «") + name + u ("» quitada (las siguientes bajan un número)"));
        }

        /** Notas escritas por la IA: [{pitch, start, length, velocity}] (pulsos relativos). */
        bool parseNotes (const juce::var& value, std::vector<compose::Note>& out, juce::String& error)
        {
            if (! value.isArray())
            {
                error = u ("«notes» tiene que ser una lista: [{\"pitch\":\"C4\",\"start\":0,\"length\":1,\"velocity\":90}].");
                return false;
            }
            if (value.getArray()->size() > maxNotesPerCall)
            {
                error = u ("Demasiadas notas en una llamada.");
                return false;
            }
            int k = 0;
            for (const auto& item : *value.getArray())
            {
                ++k;
                const auto where = u (" (nota ") + juce::String (k) + ")";
                if (! item.isObject())
                {
                    error = u ("Cada nota es un objeto con pitch, start y length") + where + ".";
                    return false;
                }
                if (error = unknownArguments (item, { "pitch", "start", "length", "velocity" }); error.isNotEmpty())
                {
                    error << where;
                    return false;
                }
                compose::Note n;
                const auto pitch = item.getProperty ("pitch", {});
                std::optional<int> parsed;
                if (pitch.isInt() || pitch.isInt64() || pitch.isDouble())
                    parsed = compose::parsePitch (juce::String (static_cast<int> (pitch)).toStdString());
                else if (pitch.isString())
                    parsed = compose::parsePitch (pitch.toString().toStdString());
                if (! parsed)
                {
                    error = u ("«pitch» no válido: usa un número MIDI (60 = Do central) o un nombre como \"C4\", \"F#3\", \"Sib2\"") + where + ".";
                    return false;
                }
                n.pitch = *parsed;
                juce::String e;
                const auto start = number (item, "start", 0.0, maxBar * 16.0, e);
                const auto length = number (item, "length", 0.01, 256.0, e);
                const auto velocity = integer (item, "velocity", 1, 127, e);
                if (e.isNotEmpty() || ! start || ! length)
                {
                    error = (e.isNotEmpty() ? e : u ("Cada nota necesita «start» y «length» en pulsos")) + where + ".";
                    return false;
                }
                n.start = *start;
                n.length = *length;
                n.velocity = velocity.value_or (100);
                out.push_back (n);
            }
            return true;
        }

        // --- Humanizar ----------------------------------------------------------------------------------------
        /** Las barras de compás, en pulsos desde 'origin' (para lo que se escribe a partir de ahí). */
        compose::BarGrid barGrid (const Project& p, double origin)
        {
            return [&p, origin] (double beat)
            {
                // Media muestra de margen: una nota en la barra puede leerse como 63,99997 pulsos
                const double absolute = origin + beat;
                const auto bar = p.map().positionAtBeat (absolute + 0.5 * p.tempoAt (absolute) / (60.0 * engineRate) + 1.0e-9).bar;
                return std::pair (std::max (p.map().beatOfBar (bar), origin) - origin, p.map().beatOfBar (bar + 1) - origin);
            };
        }

        /** "timing_ms", "velocity_variation" y "step_offsets_ms". */
        compose::FeelOptions feelArgs (const juce::var& args, int slotsPerBeat, std::uint32_t seed, juce::String& error)
        {
            compose::FeelOptions o;
            o.slotsPerBeat = slotsPerBeat;
            o.seed = seed;
            o.timingMs = number (args, "timing_ms", 0.0, 60.0, error).value_or (0.0);
            o.velocity = integer (args, "velocity_variation", 0, 64, error).value_or (0);
            const auto offsets = args.getProperty ("step_offsets_ms", {});
            if (error.isNotEmpty() || offsets.isVoid() || offsets.isUndefined())
                return o;
            const auto* list = offsets.getDynamicObject();
            if (list == nullptr)
            {
                error = u ("«step_offsets_ms» es un objeto {casilla: milisegundos}, p. ej. {\"6\": -12, \"10\": -12, \"14\": -12}.");
                return o;
            }
            const int slots = 12 * slotsPerBeat;
            for (const auto& entry : list->getProperties())
            {
                const auto name = entry.name.toString().trim();
                const int slot = name.containsOnly ("0123456789") ? name.getIntValue() : 0;
                const bool isNumber = entry.value.isInt() || entry.value.isInt64() || entry.value.isDouble();
                const double ms = isNumber ? static_cast<double> (entry.value) : 0.0;
                if (slot < 1 || slot > slots || ! isNumber || ! std::isfinite (ms) || std::abs (ms) > 100.0)
                {
                    error = u ("En «step_offsets_ms», las casillas se cuentan desde 1 y los milisegundos van de -100 a 100 (revisa «") + name + u ("»).");
                    return o;
                }
                o.slotOffsetsMs[slot] = ms;
            }
            return o;
        }

        int applyFeel (const Project& p, std::vector<compose::Note>& notes, double origin, const compose::FeelOptions& options,
                       const std::function<bool (const compose::Note&)>& touch = {})
        {
            if (options.empty())
                return 0;
            return compose::applyFeel (notes, options, barGrid (p, origin),
                                       [&p, origin] (double beat) { return p.tempoAt (origin + beat) / 60000.0; }, touch);
        }

        /** Notas que empiezan justo antes de una de las dos barras y suenan sobre todo después: se copiarían con el compás que no es. */
        int earlyNotes (const Project& p, const std::vector<int>& tracks, double fromBeat, double toBeat)
        {
            constexpr double earlyMs = 30.0;
            int count = 0;
            for (const int t : tracks)
            {
                if (! isMidiTrack (p.engine, t))
                    continue;
                for (const double bar : { fromBeat, toBeat })
                {
                    if (bar <= 0.0)
                        continue;
                    const double perMs = p.tempoAt (bar) / 60000.0;
                    for (const auto& n : soundingNotes (p, t, std::max (0.0, bar - earlyMs * perMs), bar))
                        if (bar - n.start > 0.05 * perMs && n.start + n.length - bar > bar - n.start)
                            ++count;
                }
            }
            return count;
        }

        ToolOutcome humanizeNotesTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "tracks", "from_bar", "bars", "timing_ms", "velocity_variation", "step_offsets_ms",
                                                           "steps_per_beat", "exclude", "snap_early_ms", "seed" });
            const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
            const auto bars = integer (args, "bars", 1, maxBar, error);
            const auto spb = integer (args, "steps_per_beat", 1, 8, error);
            const auto seed = integer (args, "seed", 0, 1000000, error);
            const auto snap = number (args, "snap_early_ms", 0.0, 60.0, error);
            auto options = feelArgs (args, spb.value_or (4), 0, error);
            if (error.isNotEmpty())
                return fail (error);
            options.earlyMs = snap.value_or (0.0);
            if (options.empty())
                return fail (u ("Indica qué variar: «timing_ms», «velocity_variation», «step_offsets_ms» o «snap_early_ms»."));

            std::vector<int> excluded;
            if (const auto value = args.getProperty ("exclude", {}); ! (value.isVoid() || value.isUndefined()))
            {
                if (! value.isArray())
                    return fail (u ("«exclude» es una lista de instrumentos o notas, p. ej. [\"kick\", 49]."));
                for (const auto& item : *value.getArray())
                {
                    const auto name = item.toString().toStdString();
                    auto note = compose::drumNoteFromName (name);
                    if (! note)
                        note = compose::parsePitch (name);
                    if (! note)
                        return fail (u ("Instrumento o nota desconocidos en «exclude»: «") + item.toString() + u ("»."));
                    excluded.push_back (*note);
                    if (item.isString() && ! item.toString().containsAnyOf ("0123456789"))
                    {
                        if (*note == 36) excluded.push_back (35);       // los dos bombos y las dos cajas de General MIDI
                        if (*note == 38) excluded.push_back (40);
                    }
                }
            }

            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            auto tracks = trackList (p->engine, args, error);
            if (error.isNotEmpty())
                return fail (error);
            if (! args.hasProperty ("tracks"))
                std::erase_if (tracks, [&p] (int t) { return ! isMidiTrack (p->engine, t); });
            for (const int t : tracks)
            {
                if (! isMidiTrack (p->engine, t))
                    return fail (u ("La pista ") + juce::String (t + 1) + u (" no es MIDI: no tiene notas que humanizar."));
                if (const auto locked = p->engine.clipsLocked (t); locked.isNotEmpty())
                    return fail (locked);
            }

            const int firstBar = fromBar.value_or (1);
            const double from = p->barToBeat (firstBar), to = p->barToBeat (std::min (maxBar + 1, bars ? firstBar + *bars : maxBar + 1));
            int changed = 0, kept = 0, moved = 0;
            juce::Array<juce::var> perTrack;
            for (const int t : tracks)
            {
                const auto all = soundingNotes (*p, t, 0.0, p->barToBeat (maxBar + 1));
                const double early = options.earlyMs * p->tempoAt (from) / 60000.0;
                const auto inRange = [&] (const compose::Note& n) { return n.start >= from - early - 1.0e-4 && n.start < to - 1.0e-4; };
                if (std::none_of (all.begin(), all.end(), inRange))
                    continue;
                // Se reescribe de barra a barra. Si una nota cruza una de ellas, hasta la siguiente que no cruce
                // nadie: así ninguna queda cortada.
                const auto barOf = [&] (double beat) { return p->map().positionAtBeat (beat + 1.0e-4).bar; };
                double lo = from, hi = from, lastEnd = 0.0;
                for (const auto& n : all)
                {
                    if (inRange (n))
                    {
                        lo = std::min (lo, p->map().beatOfBar (barOf (n.start)));
                        hi = std::max (hi, p->map().beatOfBar (barOf (n.start) + (options.earlyMs > 0.0 ? 2 : 1)));
                    }
                    lastEnd = std::max (lastEnd, n.start + n.length);
                }
                for (bool grew = true; grew;)
                {
                    grew = false;
                    for (const auto& n : all)
                    {
                        const double end = n.start + n.length;
                        if (n.start < lo - 1.0e-4 && end > lo + 1.0e-3)
                        {
                            lo = p->map().beatOfBar (barOf (n.start));
                            grew = true;
                        }
                        if (n.start < hi - 1.0e-4 && end > hi + 1.0e-3)
                        {
                            hi = p->map().beatOfBar (barOf (end - 1.0e-3) + 1);
                            grew = true;
                        }
                    }
                }
                std::vector<compose::Note> notes;
                for (auto n : all)
                    if (n.start >= lo - 1.0e-4 && n.start < hi - 1.0e-4)
                    {
                        n.start = std::max (0.0, n.start - lo);
                        notes.push_back (n);
                    }
                const auto before = notes.size();
                int touched = 0;
                auto feel = options;
                feel.seed = static_cast<std::uint32_t> (seed.value_or (1)) + 1000003u * static_cast<std::uint32_t> (t);     // cada pista, las suyas
                const int rescued = applyFeel (*p, notes, lo, feel, [&] (const compose::Note& n)
                {
                    auto absolute = n;
                    absolute.start += lo;
                    const bool yes = inRange (absolute) && std::find (excluded.begin(), excluded.end(), n.pitch) == excluded.end();
                    touched += yes ? 1 : 0;
                    return yes;
                });
                WriteResult r;
                if (error = writeNotes (*p, t, lo, notes, hi - lo, false, u ("Humanizar notas"), r); error.isNotEmpty())
                    return p->discard (error);
                if (static_cast<std::size_t> (r.written) != before)
                    return p->discard (u ("No se ha cambiado nada: al humanizar se habrían perdido notas en la pista ") + juce::String (t + 1) + ".");
                auto item = obj();
                item->setProperty ("track", t + 1);
                item->setProperty ("notes_changed", touched);
                item->setProperty ("notes_total", r.written);
                if (rescued > 0)
                    item->setProperty ("notes_snapped", rescued);
                perTrack.add (juce::var (item.get()));
                changed += touched;
                kept += r.written;
                moved += rescued;
            }
            if (perTrack.isEmpty())
                return fail (u ("No hay notas en esos compases."));
            auto o = obj();
            o->setProperty ("notes_changed", changed);
            o->setProperty ("notes_total", kept);
            if (moved > 0)
                o->setProperty ("notes_snapped", moved);
            o->setProperty ("tracks", perTrack);
            return finish (*p, o, juce::String (changed) + u (" notas humanizadas"));
        }

        struct CommonWrite
        {
            int track = -1;
            double start = 0.0;
            bool merge = false;
            double humanize = 0.0;
            std::uint32_t seed = 1;
            std::optional<double> lengthBeats;
        };

        std::optional<CommonWrite> commonWriteArgs (const Project& p, const juce::var& args, juce::String& error)
        {
            CommonWrite c;
            c.track = trackIndex (p.engine, args, "track", error);
            if (c.track < 0)
                return std::nullopt;
            const auto start = startBeat (p, args, error);
            const auto mode = text (args, "mode", error, false);
            const auto human = number (args, "humanize", 0.0, 1.0, error);
            const auto seed = integer (args, "seed", 0, 1000000, error);
            if (error.isNotEmpty())
                return std::nullopt;
            if (mode && *mode != "replace" && *mode != "merge")
            {
                error = u ("«mode» tiene que ser replace (sustituye lo que había en ese tramo) o merge (lo conserva).");
                return std::nullopt;
            }
            c.start = *start;
            c.merge = mode && *mode == "merge";
            c.humanize = human.value_or (0.0);
            c.seed = static_cast<std::uint32_t> (seed.value_or (1));
            return c;
        }

        ToolOutcome writeNotesTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "bar", "beat", "notes", "length_beats", "mode", "humanize", "seed",
                                                           "timing_ms", "velocity_variation", "step_offsets_ms", "steps_per_beat" });
            const auto lengthBeats = number (args, "length_beats", 0.25, 4096.0, error);
            if (error.isNotEmpty())
                return fail (error);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            auto c = commonWriteArgs (*p, args, error);
            if (! c)
                return fail (error);
            std::vector<compose::Note> notes;
            if (! parseNotes (args.getProperty ("notes", {}), notes, error))
                return fail (error);
            const auto spb = integer (args, "steps_per_beat", 1, 8, error);
            const auto feel = feelArgs (args, spb.value_or (4), c->seed, error);
            if (error.isNotEmpty())
                return fail (error);
            compose::humanize (notes, c->humanize, c->seed, true, barGrid (*p, c->start));
            applyFeel (*p, notes, c->start, feel);
            WriteResult r;
            if (error = writeNotes (*p, c->track, c->start, notes, lengthBeats.value_or (0.0), c->merge, u ("Escribir notas"), r); error.isNotEmpty())
                return fail (error);
            auto o = juce::DynamicObject::Ptr (writeResultVar (*p, c->track, r).getDynamicObject());
            return finish (*p, o, juce::String (r.written) + u (" notas en la pista ") + juce::String (c->track + 1));
        }

        /** Progresión de "progression" repetida "repeat" veces ('onceCount': acordes de una vuelta). */
        std::optional<compose::Progression> progressionArg (const Project& p, const juce::var& args, double start, juce::String& error, std::size_t& onceCount)
        {
            const auto textValue = text (args, "progression", error);
            const auto repeat = integer (args, "repeat", 1, 64, error);
            if (error.isNotEmpty())
                return std::nullopt;
            auto prog = compose::parseProgression (textValue->toStdString(), p.beatsPerBarAt (start));
            if (! prog.error.empty())
            {
                error = str (prog.error);
                return std::nullopt;
            }
            const auto once = prog.spans;
            onceCount = once.size();
            for (int k = 1; k < repeat.value_or (1); ++k)
                prog.spans.insert (prog.spans.end(), once.begin(), once.end());
            return prog;
        }

        juce::var chordNamesVar (const Project& p, const compose::Progression& prog, std::size_t count)
        {
            const auto key = parseKey (readSongInfo (p.folder).key);
            juce::Array<juce::var> list;
            for (std::size_t i = 0; i < std::min (count, prog.spans.size()); ++i)
            {
                const auto& s = prog.spans[i];
                juce::String name = s.rest ? juce::String ("N.C.")
                                           : str (theory::chordName (s.chord, dsp::NoteNaming::English, key && key->usesFlats()));
                if (key && ! s.rest)
                    name << " (" << str (theory::romanFor (s.chord, *key)) << ")";
                name << ":" << juce::String (s.beats, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
                list.add (name);
            }
            return list;
        }

        ToolOutcome writeChordsTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "bar", "beat", "progression", "repeat", "style", "centre", "velocity",
                                                           "with_bass", "mode", "humanize", "seed" });
            const auto styleId = text (args, "style", error, false);
            const auto velocity = integer (args, "velocity", 1, 127, error);
            const auto withBass = flag (args, "with_bass", error);
            const auto centreValue = args.getProperty ("centre", juce::var());
            if (error.isNotEmpty())
                return fail (error);
            const auto style = compose::chordStyleFromId (styleId.value_or ("block").toStdString());
            if (! style)
                return fail (u ("Estilo de acordes desconocido (list_styles los lista)."));
            int centre = 60;
            if (! (centreValue.isVoid() || centreValue.isUndefined()))
            {
                const auto parsed = compose::parsePitch (centreValue.toString().toStdString());
                if (! parsed || *parsed < 36 || *parsed > 96)
                    return fail (u ("«centre» es la altura media de los acordes: de C2 a C7 (por defecto C4)."));
                centre = *parsed;
            }
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            auto c = commonWriteArgs (*p, args, error);
            if (! c)
                return fail (error);
            std::size_t onceCount = 0;
            auto prog = progressionArg (*p, args, c->start, error, onceCount);
            if (! prog)
                return fail (error);
            if (error = meterProblem (*p, c->start, prog->lengthBeats()); error.isNotEmpty())
                return fail (error);
            compose::ChordOptions o;
            o.style = *style;
            o.centre = centre;
            o.velocity = velocity.value_or (90);
            o.beatsPerBar = p->beatsPerBarAt (c->start);
            o.bpm = p->tempoAt (c->start);
            o.withBass = withBass.value_or (false);
            auto notes = compose::chordNotes (prog->spans, o);
            compose::humanize (notes, c->humanize, c->seed, *style != compose::ChordStyle::strum, barGrid (*p, c->start));
            WriteResult r;
            if (error = writeNotes (*p, c->track, c->start, notes, prog->lengthBeats(), c->merge, u ("Escribir acordes"), r); error.isNotEmpty())
                return fail (error);
            auto out = juce::DynamicObject::Ptr (writeResultVar (*p, c->track, r).getDynamicObject());
            out->setProperty ("chords", chordNamesVar (*p, *prog, onceCount));
            return finish (*p, out, juce::String (prog->spans.size()) + u (" acordes (") + str (compose::chordStyles()[static_cast<size_t> (*style)].id)
                                        + u (") en la pista ") + juce::String (c->track + 1));
        }

        ToolOutcome writeBassTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "bar", "beat", "progression", "repeat", "style", "lowest", "velocity",
                                                           "mode", "humanize", "seed" });
            const auto styleId = text (args, "style", error, false);
            const auto velocity = integer (args, "velocity", 1, 127, error);
            const auto lowestValue = args.getProperty ("lowest", juce::var());
            if (error.isNotEmpty())
                return fail (error);
            const auto style = compose::bassStyleFromId (styleId.value_or ("root").toStdString());
            if (! style)
                return fail (u ("Estilo de bajo desconocido (list_styles los lista)."));
            int lowest = 28;
            if (! (lowestValue.isVoid() || lowestValue.isUndefined()))
            {
                const auto parsed = compose::parsePitch (lowestValue.toString().toStdString());
                if (! parsed || *parsed < 12 || *parsed > 72)
                    return fail (u ("«lowest» es la nota más grave del bajo: de C0 a C5 (por defecto E1, la cuerda grave)."));
                lowest = *parsed;
            }
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            auto c = commonWriteArgs (*p, args, error);
            if (! c)
                return fail (error);
            std::size_t onceCount = 0;
            auto prog = progressionArg (*p, args, c->start, error, onceCount);
            if (! prog)
                return fail (error);
            if (error = meterProblem (*p, c->start, prog->lengthBeats()); error.isNotEmpty())
                return fail (error);
            compose::BassOptions o;
            o.style = *style;
            o.lowest = lowest;
            o.velocity = velocity.value_or (100);
            o.beatsPerBar = p->beatsPerBarAt (c->start);
            auto notes = compose::bassNotes (prog->spans, o);
            compose::humanize (notes, c->humanize, c->seed, true, barGrid (*p, c->start));
            WriteResult r;
            if (error = writeNotes (*p, c->track, c->start, notes, prog->lengthBeats(), c->merge, u ("Escribir bajo"), r); error.isNotEmpty())
                return fail (error);
            auto out = juce::DynamicObject::Ptr (writeResultVar (*p, c->track, r).getDynamicObject());
            return finish (*p, out, juce::String (r.written) + u (" notas de bajo (") + str (compose::bassStyles()[static_cast<size_t> (*style)].id)
                                        + u (") en la pista ") + juce::String (c->track + 1));
        }

        ToolOutcome writeDrumsTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "bar", "beat", "bars", "rhythm", "pattern", "steps_per_beat", "swing",
                                                           "fill", "crash", "mode", "humanize", "seed", "timing_ms", "velocity_variation", "step_offsets_ms" });
            const auto rhythm = text (args, "rhythm", error, false);
            const auto bars = integer (args, "bars", 1, 512, error);
            const auto spb = integer (args, "steps_per_beat", 1, 8, error);
            const auto swing = integer (args, "swing", 50, 75, error);
            const auto fill = flag (args, "fill", error);
            const auto crash = flag (args, "crash", error);
            const auto patternValue = args.getProperty ("pattern", juce::var());
            if (error.isNotEmpty())
                return fail (error);
            const bool hasPattern = ! (patternValue.isVoid() || patternValue.isUndefined());
            if (rhythm.has_value() == hasPattern)
                return fail (u ("Indica «rhythm» (un ritmo de list_styles) o «pattern» ({\"kick\":\"x...x...\", ...}), uno de los dos."));
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            auto c = commonWriteArgs (*p, args, error);
            if (! c)
                return fail (error);

            compose::DrumPattern pattern;
            juce::String described;
            if (rhythm)
            {
                int presetBeats = 0;
                std::string exact;
                const auto preset = compose::drumPatternFromPreset (rhythm->toStdString(), &presetBeats, &exact);
                if (! preset)
                    return fail (u ("No existe el ritmo «") + *rhythm + u ("» o encaja con varios (list_styles los lista)."));
                if (const int beats = p->beatsPerBarAt (c->start); presetBeats != beats)
                    return fail (u ("El ritmo «") + str (exact) + u ("» es de ") + juce::String (presetBeats) + u (" pulsos por compás y ese compás del proyecto de ")
                                 + juce::String (beats) + ".");
                pattern = *preset;
                if (swing)
                    pattern.swing = *swing;
                described = str (exact);
            }
            else
            {
                auto* po = patternValue.getDynamicObject();
                if (po == nullptr || po->getProperties().isEmpty())
                    return fail (u ("«pattern» es un objeto {instrumento: pasos}, p. ej. {\"kick\":\"x...x...x...x...\",\"snare\":\"....x.......x...\"}."));
                for (const auto& line : po->getProperties())
                {
                    const auto note = compose::drumNoteFromName (line.name.toString().toStdString());
                    if (! note)
                        return fail (u ("Instrumento de batería desconocido: «") + line.name.toString() + u ("» (list_styles da los nombres)."));
                    if (! line.value.isString())
                        return fail (u ("Los pasos de «") + line.name.toString() + u ("» tienen que ser un texto como \"x...x...\"."));
                    pattern.lines.push_back ({ *note, line.value.toString().toStdString() });
                }
                pattern.stepsPerBeat = spb.value_or (4);
                pattern.swing = swing.value_or (50);
                described = u ("patrón propio");
            }
            compose::DrumOptions o;
            o.beatsPerBar = p->beatsPerBarAt (c->start);
            o.fill = fill.value_or (false);
            o.crashFirst = crash.value_or (false);
            // Sin "bars": la duración del patrón (al menos un compás)
            const auto probe = compose::drumNotes (pattern, o);
            if (! probe.error.empty())
                return fail (str (probe.error));
            o.bars = bars.value_or (probe.patternBars);
            auto result = compose::drumNotes (pattern, o);
            if (! result.error.empty())
                return fail (str (result.error));
            if (error = meterProblem (*p, c->start, static_cast<double> (o.bars * o.beatsPerBar)); error.isNotEmpty())
                return fail (error);
            const auto feel = feelArgs (args, pattern.stepsPerBeat, c->seed, error);
            if (error.isNotEmpty())
                return fail (error);
            compose::humanize (result.notes, c->humanize, c->seed, false);
            applyFeel (*p, result.notes, c->start, feel);
            WriteResult r;
            if (error = writeNotes (*p, c->track, c->start, result.notes, static_cast<double> (o.bars * o.beatsPerBar), c->merge, u ("Escribir batería"), r);
                error.isNotEmpty())
                return fail (error);
            auto out = juce::DynamicObject::Ptr (writeResultVar (*p, c->track, r).getDynamicObject());
            out->setProperty ("rhythm", described);
            if (! p->engine.isDrumTrack (c->track))
                out->setProperty ("note", u ("La pista no es de batería (type drums): las notas suenan con su instrumento normal."));
            return finish (*p, out, juce::String (o.bars) + u (" compases de batería (") + described + u (") en la pista ") + juce::String (c->track + 1));
        }

        ToolOutcome readNotesTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "track", "from_bar", "bars" });
            const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
            const auto bars = integer (args, "bars", 1, maxBar, error);
            if (error.isNotEmpty())
                return fail (error);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, false, error);
            if (! p)
                return fail (error);
            const int index = trackIndex (p->engine, args, "track", error);
            if (index < 0)
                return fail (error);
            if (! isMidiTrack (p->engine, index))
                return fail (u ("La pista no es MIDI: no tiene notas."));
            const double from = p->barToBeat (fromBar.value_or (1));
            const double to = p->barToBeat (bars ? fromBar.value_or (1) + *bars : maxBar + 1);
            const auto notes = soundingNotes (*p, index, from, to);
            juce::Array<juce::var> list;
            for (std::size_t i = 0; i < std::min (notes.size(), maxReadNotes); ++i)
            {
                const auto& n = notes[i];
                auto item = obj();
                // Las posiciones vienen de muestras: un golpe en el pulso 1 puede leerse como 63,99997 pulsos.
                // Con media muestra de margen cae en su compás (y no en el pulso 5 del anterior).
                const double tolerance = 0.5 * p->tempoAt (n.start) / (60.0 * engineRate) + 1.0e-9;
                const auto bar = p->map().positionAtBeat (n.start + tolerance).bar;
                item->setProperty ("bar", static_cast<int> (bar));
                item->setProperty ("beat", num (std::max (0.0, n.start - p->map().beatOfBar (bar)) + 1.0, 3));
                item->setProperty ("pitch", n.pitch);
                item->setProperty ("name", str (compose::pitchName (n.pitch)));
                item->setProperty ("length", num (n.length, 3));
                item->setProperty ("velocity", n.velocity);
                list.add (juce::var (item.get()));
            }
            auto o = obj();
            o->setProperty ("track", index + 1);
            o->setProperty ("notes", list);
            if (notes.size() > maxReadNotes)
                o->setProperty ("truncated", true);
            return ok (o, juce::String (notes.size()) + u (" notas"));
        }

        ToolOutcome clearBars (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "from_bar", "bars", "tracks", "automation" });
            const auto automation = flag (args, "automation", error);
            const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
            const auto bars = integer (args, "bars", 1, maxBar, error);
            if (error.isNotEmpty())
                return fail (error);
            if (! fromBar || ! bars)
                return fail (u ("Indica «from_bar» y «bars»."));
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            const auto tracks = trackList (p->engine, args, error);
            if (error.isNotEmpty())
                return fail (error);
            const auto from = p->toSamples (p->barToBeat (*fromBar)), to = p->toSamples (p->barToBeat (*fromBar + *bars));
            for (int t : tracks)
                if (p->engine.getTrack (t).isFrozen())
                    return fail (p->engine.clipsLocked (t));
            for (int t : tracks)
                p->engine.eraseRange (t, t, from, to, u ("Borrar compases"));
            auto o = obj();
            const auto lanes = automatedIn (*p, curveTargets (*p, args, tracks), from, to);
            if (automation.value_or (false))
            {
                for (const auto& [index, id] : lanes)
                {
                    const auto* lane = p->engine.findAutomation (index, id);
                    auto points = lane->points;
                    studio::eraseAutomationRange (points, lane->shape, from, to);
                    p->engine.setAutomationPoints (index, id, std::move (points), u ("Borrar compases"));
                }
                o->setProperty ("curves_cleared", static_cast<int> (lanes.size()));
            }
            else if (! lanes.empty())
                p->session.notices.add (u ("En esos compases hay automatización y se ha dejado como estaba: con «automation»: true también se borra."));
            o->setProperty ("from_bar", *fromBar);
            o->setProperty ("bars", *bars);
            o->setProperty ("tracks", static_cast<int> (tracks.size()));
            return finish (*p, o, u ("Borrados ") + juce::String (*bars) + u (" compases desde el ") + juce::String (*fromBar));
        }

        ToolOutcome copyBars (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "from_bar", "bars", "to_bar", "times", "tracks", "automation" });
            const auto automation = flag (args, "automation", error);
            const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
            const auto bars = integer (args, "bars", 1, maxBar, error);
            const auto toBar = integer (args, "to_bar", 1, maxBar, error);
            const auto times = integer (args, "times", 1, 64, error);
            if (error.isNotEmpty())
                return fail (error);
            if (! fromBar || ! bars || ! toBar)
                return fail (u ("Indica «from_bar», «bars» y «to_bar»."));
            const int count = times.value_or (1);
            if (*toBar < *fromBar + *bars && *toBar + *bars * count > *fromBar)
                return fail (u ("El destino se solapa con lo que se copia: elige un «to_bar» fuera de ese tramo."));
            if (*toBar + *bars * count > maxBar)
                return fail (u ("Se pasa del compás ") + juce::String (maxBar) + ".");
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            const auto tracks = trackList (p->engine, args, error);
            if (error.isNotEmpty())
                return fail (error);
            const auto from = p->toSamples (p->barToBeat (*fromBar)), to = p->toSamples (p->barToBeat (*fromBar + *bars));
            // Con cambios de tempo por medio, el destino puede durar otra cosa: las notas se vuelven a escribir en
            // sus pulsos; el audio no se puede estirar
            const double fromBeat = p->barToBeat (*fromBar), lengthBeats = p->barToBeat (*fromBar + *bars) - fromBeat;
            bool sameTempo = true, sameMeter = true;
            for (int k = 0; k < count; ++k)
                for (int b = 0; b < *bars; ++b)
                {
                    const int source = *fromBar + b, target = *toBar + k * *bars + b;
                    sameMeter = sameMeter && p->map().beatsPerBarOfBar (source) == p->map().beatsPerBarOfBar (target);
                    sameTempo = sameTempo && std::abs (p->tempoAt (p->barToBeat (source)) - p->tempoAt (p->barToBeat (target))) < 1.0e-9;
                }
            if (! sameMeter)
                return fail (u ("Los compases de origen y de destino no tienen los mismos pulsos."));
            for (int t : tracks)
            {
                if (p->engine.getTrack (t).isFrozen())
                    return fail (p->engine.clipsLocked (t));
                if (! sameTempo && ! isMidiTrack (p->engine, t) && ! p->engine.copyRange (t, t, from, to).tracks.front().empty())
                    return fail (u ("La pista ") + juce::String (t + 1) + u (" tiene audio en esos compases y el destino va a otro tempo: no se puede copiar sin descolocarlo."));
            }
            if (const int early = earlyNotes (*p, tracks, fromBeat, fromBeat + lengthBeats); early > 0)
                p->session.notices.add (juce::String (early) + u (" notas caen unas milésimas antes de la barra donde empieza o termina lo copiado, así que cuentan en el compás anterior. "
                                                                   "Si son de un proyecto humanizado con una versión antigua, arréglalas con humanize_notes y «snap_early_ms»: 30, y vuelve a copiar."));
            for (int t : tracks)
            {
                if (p->engine.getTrack (t).isBus() || (! sameTempo && ! isMidiTrack (p->engine, t)))
                    continue;
                const auto clip = p->engine.copyRange (t, t, from, to);
                auto notes = sameTempo ? std::vector<compose::Note> {} : soundingNotes (*p, t, fromBeat, fromBeat + lengthBeats);
                for (auto& n : notes)
                    n.start = std::max (0.0, n.start - fromBeat);
                for (int k = 0; k < count; ++k)
                {
                    const double target = p->barToBeat (*toBar + k * *bars);
                    WriteResult written;
                    if (sameTempo)
                        p->engine.paste (clip, t, p->toSamples (target), u ("Copiar compases"));
                    else if (error = writeNotes (*p, t, target, notes, lengthBeats, false, u ("Copiar compases"), written); error.isNotEmpty())
                        return p->discard (error);
                }
            }
            auto o = obj();
            const auto lanes = automatedIn (*p, curveTargets (*p, args, tracks), from, to);
            if (automation.value_or (false))
            {
                for (const auto& [index, id] : lanes)
                {
                    const auto* lane = p->engine.findAutomation (index, id);
                    const auto shape = lane->shape;
                    const auto part = studio::copyAutomationRange (lane->points, shape, from, to);
                    auto points = lane->points;
                    for (int k = 0; k < count; ++k)
                    {
                        // Por pulsos: con otro tempo en el destino, cada punto cae en su sitio del compás
                        const double target = p->barToBeat (*toBar + k * *bars);
                        const auto at = p->toSamples (target), length = p->toSamples (target + lengthBeats) - at;
                        auto moved = part;
                        for (auto& point : moved)
                            point.position = point.position >= to - from - 1
                                                 ? length - 1
                                                 : std::clamp<std::int64_t> (p->toSamples (target + p->toBeats (from + point.position) - fromBeat) - at, 0, length - 1);
                        studio::pasteAutomationRange (points, shape, at, length, moved);
                    }
                    p->engine.setAutomationPoints (index, id, std::move (points), u ("Copiar compases"));
                }
                o->setProperty ("curves_copied", static_cast<int> (lanes.size()));
            }
            else if (! lanes.empty())
                p->session.notices.add (u ("En esos compases hay automatización y no se ha copiado: con «automation»: true se copia también."));
            o->setProperty ("from_bar", *fromBar);
            o->setProperty ("bars", *bars);
            o->setProperty ("to_bar", *toBar);
            o->setProperty ("times", count);
            o->setProperty ("tracks", static_cast<int> (tracks.size()));
            return finish (*p, o, u ("Copiados ") + juce::String (*bars) + u (" compases del ") + juce::String (*fromBar) + u (" al ") + juce::String (*toBar)
                                      + (count > 1 ? u (" (") + juce::String (count) + u (" veces)") : juce::String()));
        }

        ToolOutcome setMaster (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "preset", "effects", "volume_db", "automation" });
            const auto volume = number (args, "volume_db", -60.0, 3.5, error);
            if (error.isNotEmpty())
                return fail (error);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            juce::String description;
            auto chain = chainXml (p->engine, -1, args, "preset", "effects", error, description);
            if (error.isNotEmpty())
                return fail (error);
            juce::StringArray changed, lostCurves;
            if (chain != nullptr)
            {
                lostCurves = p->engine.loadMasterPreset (*chain);
                changed.add (u ("efectos: ") + description);
            }
            if (volume)
            {
                p->engine.setMasterVolume (fromDb (*volume));
                changed.add (u ("volumen general"));
            }
            if (args.hasProperty ("automation"))
            {
                int curves = 0;
                if (error = applyAutomation (*p, studio::StudioEngine::masterIndex, args.getProperty ("automation", {}), curves); error.isNotEmpty())
                    return p->discard (error);
                if (curves > 0)
                    changed.add (u ("automatización"));
            }
            if (changed.isEmpty())
                return fail (u ("No hay nada que cambiar."));
            p->engine.markDirty();
            auto o = obj();
            o->setProperty ("master_volume_db", num (toDb (p->engine.getMasterVolume()), 1));
            o->setProperty ("master_effects", chainVar (p->engine.getMasterChain(), nullptr));
            reportLostCurves (*p, *o, lostCurves);
            if (! p->engine.getAutomation (studio::StudioEngine::masterIndex).empty())
                o->setProperty ("automation", automationVar (*p, studio::StudioEngine::masterIndex));
            return finish (*p, o, u ("Máster: ") + changed.joinIntoString (", "));
        }

        ToolOutcome importAudioTool (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "project", "path", "track", "name", "bar", "beat" });
            const auto path = text (args, "path", error);
            const auto name = text (args, "name", error, false);
            if (error.isNotEmpty())
                return fail (error);
            juce::File input;
            if (error = checkInput (ctx, *path, input); error.isNotEmpty())
                return fail (error);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            const auto start = startBeat (*p, args, error);
            if (! start)
                return fail (error);
            int index = -1;
            bool created = false;
            if (args.hasProperty ("track"))
            {
                index = trackIndex (p->engine, args, "track", error);
                if (index < 0)
                    return fail (error);
                if (isMidiTrack (p->engine, index))
                    return fail (u ("El audio va en una pista de audio, no en una MIDI."));
            }
            else
            {
                const auto trackName = name.value_or (input.getFileNameWithoutExtension()).trim().substring (0, 60);
                index = p->engine.addTrack (trackName.isNotEmpty() ? trackName : u ("Audio"), studio::TrackSource::input, 0, false);
                if (index < 0)
                    return fail (u ("No se pudo crear la pista (¿máximo de pistas?)."));
                created = true;
            }
            if (error = p->engine.importAudio (index, input, p->toSamples (*start)); error.isNotEmpty())
            {
                if (created)
                    p->engine.removeTrack (index);
                return fail (error);
            }
            auto o = obj();
            o->setProperty ("track", index + 1);
            o->setProperty ("from_bar", num (p->toBar (*start), 3));
            return finish (*p, o, u ("Audio importado en la pista ") + juce::String (index + 1));
        }

        // --- Exportar ---------------------------------------------------------------------------------------------
        /** El proyecto tal como está guardado, para calcularlo aparte mientras se sigue componiendo. */
        struct RenderSource
        {
            juce::File folder, libraryFile;
            juce::String xml;

            juce::String open (studio::StudioEngine& engine, juce::StringArray& warnings) const
            {
                prepareEngine (engine, [file = libraryFile] { return file; });
                const auto problems = engine.openSnapshot (folder, xml);
                if (! engine.hasProject())
                    return problems.isNotEmpty() ? problems : u ("No se pudo abrir el proyecto.");
                trimRoundingOverlaps (engine);
                warnings.addArray (engine.takeWarnings());
                warnings.removeDuplicates (false);
                return {};
            }
        };

        std::optional<RenderSource> renderSource (const Project& p, const ToolContext& ctx, juce::String& error)
        {
            RenderSource s { p.folder, ctx.libraryFile, p.folder.getChildFile ("project.xml").loadFileAsString() };
            if (s.xml.isEmpty())
                error = u ("No se pudo leer el proyecto.");
            else if (p.engine.getProjectLength() <= 0)
                error = u ("El proyecto no tiene nada que mezclar todavía.");
            return error.isEmpty() ? std::optional (std::move (s)) : std::nullopt;
        }

        double secondsOf (const juce::File& file)
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            return reader != nullptr && reader->sampleRate > 0.0 ? static_cast<double> (reader->lengthInSamples) / reader->sampleRate : 0.0;
        }

        void addWarnings (juce::DynamicObject& o, const juce::StringArray& list)
        {
            if (list.isEmpty())
                return;
            juce::Array<juce::var> warnings;
            for (const auto& w : list)
                warnings.add (w);
            o.setProperty ("warnings", warnings);
        }

        ToolOutcome runMix (const RenderSource& source, const juce::File& output, const studio::StudioEngine::ExportOptions& options,
                            const BackgroundJobs::Reporter& report)
        {
            report.stage ("loading");
            studio::StudioEngine engine;
            juce::StringArray warnings;
            if (const auto error = source.open (engine, warnings); error.isNotEmpty())
                return fail (error);
            report.stage ("rendering");
            studio::StudioEngine::ExportReport measured;
            if (const auto error = engine.exportMix (output, report.progress, options, &measured); error.isNotEmpty())
                return fail (error);
            const double seconds = secondsOf (output);
            auto o = obj();
            o->setProperty ("output", output.getFullPathName());
            o->setProperty ("duration_s", num (seconds, 2));
            o->setProperty ("integrated_lufs", num (measured.integrated, 1));
            o->setProperty ("true_peak_dbtp", num (measured.truePeak, 1));
            if (options.normalize)
            {
                o->setProperty ("integrated_before_lufs", num (measured.integratedBefore, 1));
                o->setProperty ("target_lufs", num (options.targetLufs, 1));
                o->setProperty ("gain_db", num (measured.appliedGainDb, 1));
                o->setProperty ("limiter_max_reduction_db", num (measured.limiterMaxDb, 1));
            }
            if (measured.truePeak > -0.1 && ! options.normalize)
                warnings.add (u ("La mezcla llega a 0 dBTP o más: baja volúmenes, usa normalize_lufs o masteriza con master_audio."));
            warnings.addArray (measured.warnings);
            addWarnings (*o, warnings);
            return ok (o, u ("Mezcla en «") + output.getFileName() + u ("»: ") + juce::String (seconds, 1) + " s, "
                              + juce::String (measured.integrated, 1) + " LUFS");
        }

        ToolOutcome runStems (const RenderSource& source, const juce::File& folder, const std::vector<studio::StudioEngine::StemGroup>& groups,
                              bool throughMaster, const BackgroundJobs::Reporter& report)
        {
            report.stage ("loading");
            studio::StudioEngine engine;
            juce::StringArray warnings;
            if (const auto error = source.open (engine, warnings); error.isNotEmpty())
                return fail (error);
            report.stage ("rendering");
            juce::Array<juce::File> files;
            if (const auto error = engine.exportStems (folder, report.progress, throughMaster, &files, groups); error.isNotEmpty())
            {
                if (folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
                    folder.deleteFile();
                return fail (error);
            }
            auto o = obj();
            o->setProperty ("folder", folder.getFullPathName());
            juce::Array<juce::var> list;
            for (const auto& file : files)
                list.add (file.getFullPathName());
            o->setProperty ("files", list);
            o->setProperty ("duration_s", num (files.isEmpty() ? 0.0 : secondsOf (files[0]), 2));
            addWarnings (*o, warnings);
            return ok (o, juce::String (files.size()) + u (" archivos en «") + folder.getFileName() + u ("», todos desde el segundo 0"));
        }

        juce::var jobVar (const BackgroundJobs::Status& s)
        {
            auto o = obj();
            o->setProperty ("job", s.id);
            o->setProperty ("state", BackgroundJobs::key (s.state));
            if (const auto* request = s.request.getDynamicObject())
                for (const auto& item : request->getProperties())
                    o->setProperty (item.name, item.value);
            if (s.state == BackgroundJobs::State::running)
            {
                if (s.stage.isNotEmpty())
                    o->setProperty ("stage", s.stage);
                o->setProperty ("progress", num (s.progress, 3));
                if (s.progress > 0.02)
                    o->setProperty ("remaining_s", num (s.seconds * (1.0 - s.progress) / s.progress, 0));
            }
            if (s.state != BackgroundJobs::State::queued)
                o->setProperty ("elapsed_s", num (s.seconds, 1));
            if (s.state == BackgroundJobs::State::done)
                o->setProperty ("result", s.result);
            if (s.state == BackgroundJobs::State::failed)
                o->setProperty ("error", s.error);
            return juce::var (o.get());
        }

        /** Encola una exportación y responde con su identificador, o la espera (wait, o desde la línea de órdenes). */
        ToolOutcome launch (const ToolContext& ctx, bool wait, juce::DynamicObject::Ptr request, const juce::File& output, BackgroundJobs::Work work,
                            const Progress& progress)
        {
            const auto jobs = ctx.jobs != nullptr ? ctx.jobs : std::make_shared<BackgroundJobs>();
            const auto id = jobs->start ("render", juce::var (request.get()), { output }, std::move (work));
            if (id.isEmpty())
                return fail (u ("Hay demasiadas exportaciones en la cola: espera a que terminen o cancela alguna con render_cancel."));
            if (! wait && ctx.jobs != nullptr)
            {
                const auto status = jobs->status (id);
                auto o = juce::DynamicObject::Ptr (jobVar (*status).getDynamicObject());
                o->setProperty ("next", u ("Se está haciendo en segundo plano. Pregunta con render_status (admite wait_s) y, si ya no hace falta, render_cancel."));
                return ok (o, u ("Exportación en marcha: ") + id);
            }
            bool stopped = false;
            auto status = jobs->wait (id, -1.0, [&] (double x) { stopped = progress && ! progress (x); return ! stopped; });
            if (stopped)
            {
                jobs->cancel (id);
                status = jobs->wait (id, -1.0);
            }
            if (! status || status->state != BackgroundJobs::State::done)
                return fail (status && status->error.isNotEmpty() ? status->error : u ("Exportación cancelada."));
            return ok (juce::DynamicObject::Ptr (status->result.getDynamicObject()), u ("Exportación terminada"));
        }

        /** Destino de una exportación: libre en el disco y sin que lo vaya a escribir otra que esté en la cola. */
        juce::String checkRenderOutput (const ToolContext& ctx, const Project& p, const juce::String& path, juce::File& out)
        {
            if (auto error = checkOutput (ctx, path, p.folder.getChildFile ("project.xml"), out); error.isNotEmpty())
                return error;
            if (ctx.jobs != nullptr)
                out = ctx.jobs->freeFile (juce::File (path));
            return {};
        }

        // --- Voz cantada ----------------------------------------------------------------------------------------
        std::shared_ptr<const singing::VoiceBank> voiceBank (const ToolContext& ctx, juce::String& error)
        {
            if (ctx.voiceFolder != juce::File())
                return singing::VoiceBank::open (ctx.voiceFolder, error);
            auto bank = singing::installedVoice (singing::chiaki());
            if (bank == nullptr)
                error = u ("La voz no está instalada. La tiene que instalar el usuario, porque hay que aceptar sus condiciones de uso: en el programa, "
                           "Estudio → botón derecho en una toma MIDI → «Cantar con letra...» → «Descargar la voz».");
            return bank;
        }

        ToolOutcome listVoices (const juce::var& args, const ToolContext& ctx)
        {
            if (const auto error = unknownArguments (args, {}); error.isNotEmpty())
                return fail (error);
            const auto& voice = singing::chiaki();
            juce::String problem, reason;
            const auto bank = voiceBank (ctx, problem);
            const bool possible = singing::canSing (reason);
            auto v = obj();
            v->setProperty ("name", voice.name);
            v->setProperty ("version", bank != nullptr ? bank->version : juce::String (voice.version));
            v->setProperty ("installed", bank != nullptr);
            v->setProperty ("ready", bank != nullptr && possible);
            if (bank == nullptr || ! possible)
                v->setProperty ("problem", bank == nullptr ? problem : reason);
            juce::Array<juce::var> languages;
            for (const auto* l : { "es", "es-419", "en" })
                languages.add (juce::String (l));
            v->setProperty ("languages", languages);
            v->setProperty ("lowest", str (compose::pitchName (voice.lowestPitch)));
            v->setProperty ("highest", str (compose::pitchName (voice.highestPitch)));
            v->setProperty ("credit", juce::String (voice.credit));
            v->setProperty ("terms", juce::String (voice.termsUrl));
            v->setProperty ("notes", u ("Voz femenina. Canta mejor en japonés, inglés y chino que en español, que según su autora puede tener alguna pronunciación inexacta. "
                                        "Las canciones se pueden publicar y vender poniendo el crédito."));
            auto o = obj();
            o->setProperty ("voices", juce::Array<juce::var> { juce::var (v.get()) });
            return ok (o, juce::String (voice.name) + (bank != nullptr ? u (": instalada") : u (": sin instalar")));
        }

        /** Pone en sus proyectos las voces ya terminadas (hilo de las herramientas) y olvida las que fallaron o se cancelaron. */
        void settleVocals (ComposeSession::Impl& session, BackgroundJobs& jobs)
        {
            for (std::size_t i = 0; i < session.vocals.size();)
            {
                const auto status = jobs.status (session.vocals[i].job);
                if (status && ! status->finished())
                {
                    ++i;
                    continue;
                }
                const auto vocal = std::move (session.vocals[i]);
                session.vocals.erase (session.vocals.begin() + static_cast<std::ptrdiff_t> (i));
                if (! status || status->state != BackgroundJobs::State::done)
                    continue;
                // El resultado del trabajo es este mismo objeto: render_status enseña lo que se le añada
                auto* result = status->result.getDynamicObject();
                auto error = session.open (vocal.folder);
                int index = -1;
                if (error.isEmpty())
                {
                    auto& e = *session.engine;
                    index = vocal.trackId > 0 ? e.trackIndexForId (vocal.trackId) : -1;
                    if (index < 0)      // pista nueva, o la que había ya no está. Si dos frases pidieron la misma pista nueva, comparten la primera
                        for (int t = 0; t < e.getNumTracks(); ++t)
                            if (! isMidiTrack (e, t) && ! e.getTrack (t).isBus() && e.getTrack (t).name.equalsIgnoreCase (vocal.trackName))
                                index = t;
                    error = singing::placeVocal (e, index, vocal.trackName, vocal.plan, *vocal.audio, vocal.melodyStart);
                    if (error.isEmpty())
                        error = session.save();
                }
                if (result != nullptr)
                {
                    result->setProperty ("placed", error.isEmpty());
                    if (error.isEmpty())
                    {
                        result->setProperty ("track", index + 1);
                        result->setProperty ("track_name", session.engine->getTrack (index).name);
                    }
                    else
                        result->setProperty ("error", error);
                }
                if (error.isNotEmpty())
                {
                    session.stamp = 0;
                    session.notices.add (u ("No se pudo poner la voz en el proyecto: ") + error);
                }
            }
        }

        /** Aviso si a un proyecto todavía le falta una voz que se está cantando (exportar ahora la dejaría fuera). */
        juce::String vocalsPending (const Project& p)
        {
            for (const auto& v : p.session.vocals)
                if (v.folder == p.folder)
                    return u ("Todavía se está cantando una voz de este proyecto (") + v.job + u ("): espera a que termine con render_status, o cancélala con render_cancel.");
            return {};
        }

        ToolOutcome singLyrics (const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            juce::String error = unknownArguments (args, { "project", "track", "lyrics", "language", "from_bar", "bars", "vocal_track", "transpose",
                                                           "expression", "breath", "tension", "gender", "draft", "preview", "wait" });
            const auto lyrics = text (args, "lyrics", error);
            const auto language = text (args, "language", error, false);
            const auto fromBar = integer (args, "from_bar", 1, maxBar, error);
            const auto bars = integer (args, "bars", 1, maxBar, error);
            const auto transpose = integer (args, "transpose", -36, 36, error);
            const auto expression = number (args, "expression", 0.0, 100.0, error);
            const auto breath = number (args, "breath", -100.0, 100.0, error);
            const auto tension = number (args, "tension", -100.0, 100.0, error);
            const auto gender = number (args, "gender", -100.0, 100.0, error);
            const auto draft = flag (args, "draft", error);
            const auto preview = flag (args, "preview", error);
            const auto wait = flag (args, "wait", error);
            if (error.isNotEmpty())
                return fail (error);
            singing::VocalSettings settings;
            settings.lyrics = *lyrics;
            if (language && ! singing::languageFromCode (language->toStdString(), settings.language))
                return fail (u ("«language» es es (España), es-419 (América) o en."));
            settings.transpose = transpose.value_or (0);
            settings.sound = { expression.value_or (100.0), breath.value_or (0.0), tension.value_or (0.0), gender.value_or (0.0), draft.value_or (false) };

            const bool onlyPreview = preview.value_or (false);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, ! onlyPreview, error);
            if (! p)
                return fail (error);
            const int index = trackIndex (p->engine, args, "track", error);
            if (index < 0)
                return fail (error);
            if (! isMidiTrack (p->engine, index) || p->engine.isDrumTrack (index))
                return fail (u ("«track» es la pista MIDI con la melodía que se canta (escríbela con write_notes)."));

            // Dónde va: una pista de audio que ya existe, o una nueva
            int trackId = 0;
            auto trackName = u ("Voz");
            if (const auto v = args.getProperty ("vocal_track", {}); ! (v.isVoid() || v.isUndefined()))
            {
                if (v.isString())
                {
                    trackName = v.toString().trim().substring (0, 60);
                    if (trackName.isEmpty())
                        return fail (u ("«vocal_track» no puede estar vacío."));
                }
                else
                {
                    const int t = trackIndex (p->engine, args, "vocal_track", error);
                    if (t < 0)
                        return fail (error);
                    trackName = p->engine.getTrack (t).name;
                    trackId = p->engine.getTrack (t).id;
                }
            }
            for (int t = 0; t < p->engine.getNumTracks() && trackId == 0; ++t)
                if (p->engine.getTrack (t).name.equalsIgnoreCase (trackName))
                    trackId = p->engine.getTrack (t).id;
            if (trackId > 0)
            {
                const int t = p->engine.trackIndexForId (trackId);
                if (isMidiTrack (p->engine, t) || p->engine.getTrack (t).isBus())
                    return fail (u ("La voz va en una pista de audio: elige otro nombre en «vocal_track» y se crea una nueva."));
                if (const auto locked = p->engine.clipsLocked (t); locked.isNotEmpty())
                    return fail (locked);
            }

            const double from = p->barToBeat (fromBar.value_or (1));
            const double to = p->barToBeat (bars ? std::min (maxBar + 1, fromBar.value_or (1) + *bars) : maxBar + 1);
            const auto origin = p->toSamples (from);
            std::vector<singing::MelodyNote> notes;
            for (const auto& n : soundingNotes (*p, index, from, to))
            {
                const auto start = p->toSamples (n.start), end = p->toSamples (n.start + n.length);
                notes.push_back ({ static_cast<double> (start - origin) / engineRate, static_cast<double> (end - start) / engineRate, n.pitch });
            }
            juce::String voiceProblem;
            const auto bank = voiceBank (ctx, voiceProblem);
            const auto plan = singing::planVocal (settings, std::move (notes), bank.get());

            auto o = obj();
            o->setProperty ("syllables", static_cast<int> (plan.lyrics.syllables.size()));
            o->setProperty ("notes_needed", plan.lyrics.notesNeeded());
            o->setProperty ("melody_notes", static_cast<int> (plan.melody.size()));
            o->setProperty ("sung", plan.describe (400));
            juce::Array<juce::var> warnings;
            for (const auto& w : plan.warnings)
                warnings.add (w);
            if (! warnings.isEmpty())
                o->setProperty ("warnings", warnings);
            if (onlyPreview)
            {
                o->setProperty ("ok", plan.ok());
                if (! plan.ok())
                    o->setProperty ("problems", plan.errors.joinIntoString (" "));
                o->setProperty ("voice_installed", bank != nullptr);
                return ok (o, plan.ok() ? u ("La letra encaja con la melodía") : plan.errors.joinIntoString (" "));
            }
            if (! plan.ok())
                return fail (plan.errors.joinIntoString (" "));
            if (bank == nullptr)
                return fail (voiceProblem);
            if (juce::String reason; ! singing::canSing (reason))
                return fail (reason);

            const auto audio = std::make_shared<singing::SungAudio>();
            auto work = [singer = p->session.singer, bank, plan, audio, result = juce::var (o.get())] (const BackgroundJobs::Reporter& report)
            {
                if (! singer->isLoaded() || singer->getBank()->folder != bank->folder)
                {
                    report.stage ("loading");
                    if (const auto problem = singer->load (bank); problem.isNotEmpty())
                        return fail (problem);
                }
                report.stage ("singing");
                if (const auto problem = singing::singPlan (*singer, plan, *audio, report.progress); problem.isNotEmpty())
                    return fail (problem);
                auto* r = result.getDynamicObject();
                r->setProperty ("duration_s", num (audio->audio.getNumSamples() / singing::voiceSampleRate, 1));
                r->setProperty ("credit", juce::String (singing::chiaki().credit));
                return ToolOutcome { false, result, u ("Voz cantada") };
            };

            const auto jobs = ctx.jobs != nullptr ? ctx.jobs : std::make_shared<BackgroundJobs>();
            auto request = obj();
            request->setProperty ("project", p->folder.getFullPathName());
            request->setProperty ("vocal_track", trackName);
            const auto id = jobs->start ("sing", juce::var (request.get()), {}, std::move (work));
            if (id.isEmpty())
                return fail (u ("Hay demasiadas exportaciones en la cola: espera a que terminen o cancela alguna con render_cancel."));
            p->session.vocals.push_back ({ id, p->folder, trackId, trackName, origin, plan, audio });
            if (! wait.value_or (false) && ctx.jobs != nullptr)
            {
                auto r = juce::DynamicObject::Ptr (jobVar (*jobs->status (id)).getDynamicObject());
                r->setProperty ("sung", plan.describe (400));
                if (! warnings.isEmpty())
                    r->setProperty ("warnings", warnings);
                r->setProperty ("next", u ("Se está cantando en segundo plano. Pregunta con render_status (admite wait_s) hasta que state sea done: entonces ya está en su pista. "
                                           "Con render_cancel se cancela."));
                return ok (r, u ("Cantando: ") + id);
            }
            bool stopped = false;
            auto status = jobs->wait (id, -1.0, [&] (double x) { stopped = progress && ! progress (x); return ! stopped; });
            if (stopped)
            {
                jobs->cancel (id);
                status = jobs->wait (id, -1.0);
            }
            settleVocals (p->session, *jobs);
            if (! status || status->state != BackgroundJobs::State::done)
                return fail (status && status->error.isNotEmpty() ? status->error : u ("Cancelado."));
            if (const auto problem = o->getProperty ("error").toString(); problem.isNotEmpty())
                return fail (problem);
            return ok (o, u ("Voz en la pista «") + trackName + u ("»"));
        }

        ToolOutcome renderMix (const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            juce::String error = unknownArguments (args, { "project", "output", "normalize_lufs", "ceiling_dbtp", "wait" });
            const auto outPath = text (args, "output", error);
            const auto lufs = number (args, "normalize_lufs", -30.0, -5.0, error);
            const auto ceiling = number (args, "ceiling_dbtp", -6.0, 0.0, error);
            const auto wait = flag (args, "wait", error);
            if (error.isNotEmpty())
                return fail (error);
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            if (error = vocalsPending (*p); error.isNotEmpty())
                return fail (error);
            juce::File output;
            if (error = checkRenderOutput (ctx, *p, *outPath, output); error.isNotEmpty())
                return fail (error);
            if (! output.hasFileExtension (".wav"))
                return fail (u ("La mezcla se exporta en .wav (24 bits). Para MP3 o FLAC usa después convert_audio o master_audio."));
            const auto source = renderSource (*p, ctx, error);
            if (! source)
                return fail (error);
            studio::StudioEngine::ExportOptions options;
            options.normalize = lufs.has_value();
            options.targetLufs = lufs.value_or (-14.0);
            options.ceilingDb = ceiling.value_or (-1.0);
            auto request = obj();
            request->setProperty ("project", p->folder.getFullPathName());
            request->setProperty ("output", output.getFullPathName());
            return launch (ctx, wait.value_or (false), request, output,
                           [source = *source, output, options] (const BackgroundJobs::Reporter& report) { return runMix (source, output, options, report); }, progress);
        }

        ToolOutcome renderStems (const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            juce::String error = unknownArguments (args, { "project", "folder", "tracks", "groups", "through_master", "wait" });
            const auto outPath = text (args, "folder", error);
            const auto throughMaster = flag (args, "through_master", error);
            const auto wait = flag (args, "wait", error);
            if (error.isNotEmpty())
                return fail (error);
            if (args.hasProperty ("tracks") && args.hasProperty ("groups"))
                return fail (u ("Usa «tracks» (un archivo por pista) o «groups» (un archivo por grupo), no los dos."));
            SessionHolder holder (ctx);
            auto p = openProject (holder, ctx, args, true, error);
            if (! p)
                return fail (error);
            if (error = vocalsPending (*p); error.isNotEmpty())
                return fail (error);
            juce::File folder;
            if (error = checkRenderOutput (ctx, *p, *outPath, folder); error.isNotEmpty())
                return fail (error);
            const auto source = renderSource (*p, ctx, error);
            if (! source)
                return fail (error);

            std::vector<studio::StudioEngine::StemGroup> groups;
            if (args.hasProperty ("tracks"))
            {
                for (const int t : trackList (p->engine, args, error))
                    groups.push_back ({ p->engine.getTrack (t).name, { t } });
            }
            else if (const auto value = args.getProperty ("groups", {}); ! (value.isVoid() || value.isUndefined()))
            {
                const auto shape = u ("«groups» es una lista de {\"name\": \"Ritmo\", \"tracks\": [\"Batería\", \"Bajo\"]}.");
                if (! value.isArray() || value.getArray()->isEmpty() || value.getArray()->size() > studio::StudioEngine::maxTracks)
                    return fail (shape);
                for (const auto& item : *value.getArray())
                {
                    if (! item.isObject() || ! item.hasProperty ("tracks"))
                        return fail (shape);
                    error = unknownArguments (item, { "name", "tracks" });
                    const auto name = text (item, "name", error);
                    if (error.isNotEmpty())
                        return fail (error);
                    groups.push_back ({ name->trim().substring (0, 60), trackList (p->engine, item, error) });
                }
            }
            if (error.isNotEmpty())
                return fail (error);
            for (const auto& group : groups)
                if (std::all_of (group.tracks.begin(), group.tracks.end(), [&p] (int t) { return p->engine.getControls (t).mute.load(); }))
                    return fail (u ("«") + group.name + u ("» está en silencio: quítaselo o no la exportes."));
            auto request = obj();
            request->setProperty ("project", p->folder.getFullPathName());
            request->setProperty ("folder", folder.getFullPathName());
            return launch (ctx, wait.value_or (false), request, folder,
                           [source = *source, folder, groups, master = throughMaster.value_or (false)] (const BackgroundJobs::Reporter& report)
                           { return runStems (source, folder, groups, master, report); }, progress);
        }

        ToolOutcome renderStatus (const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            juce::String error = unknownArguments (args, { "job", "wait_s" });
            const auto id = text (args, "job", error, false);
            const auto seconds = number (args, "wait_s", 0.0, 25.0, error);
            if (error.isNotEmpty())
                return fail (error);
            if (ctx.jobs == nullptr)
                return fail (u ("Las exportaciones en segundo plano solo existen en el servidor MCP: desde la línea de órdenes, render_mix espera hasta terminar."));
            if (! id)
            {
                juce::Array<juce::var> list;
                for (const auto& s : ctx.jobs->list())
                    list.add (jobVar (s));
                auto o = obj();
                o->setProperty ("jobs", list);
                return ok (o, juce::String (list.size()) + u (" exportaciones"));
            }
            const auto status = seconds ? ctx.jobs->wait (*id, *seconds, progress) : ctx.jobs->status (*id);
            if (! status)
                return fail (u ("No existe la exportación «") + *id + u ("» (se olvidan al cerrar el servidor)."));
            if (ctx.compose != nullptr)
                settleVocals (*ctx.compose->impl, *ctx.jobs);       // si era una voz, ya queda en su pista
            return ok (juce::DynamicObject::Ptr (jobVar (*status).getDynamicObject()), *id + ": " + BackgroundJobs::key (status->state));
        }

        ToolOutcome renderCancel (const juce::var& args, const ToolContext& ctx)
        {
            juce::String error = unknownArguments (args, { "job" });
            const auto id = text (args, "job", error);
            if (error.isNotEmpty())
                return fail (error);
            const auto before = ctx.jobs != nullptr ? ctx.jobs->status (*id) : std::nullopt;
            if (! before)
                return fail (u ("No existe la exportación «") + *id + u ("» (se olvidan al cerrar el servidor)."));
            if (before->finished() || ! ctx.jobs->cancel (*id))
                return fail (u ("Esa exportación ya había terminado."));
            // El motor lo mira en cada bloque: casi siempre ya está recogido antes de responder
            const auto status = ctx.jobs->wait (*id, 5.0);
            return ok (juce::DynamicObject::Ptr (jobVar (*status).getDynamicObject()), *id + ": " + BackgroundJobs::key (status->state));
        }

        // --- Esquemas ------------------------------------------------------------------------------------
        juce::var arrayOf (const juce::var& items, const juce::String& description)
        {
            auto p = obj();
            p->setProperty ("type", "array");
            p->setProperty ("items", items);
            p->setProperty ("description", description);
            return juce::var (p.get());
        }

        juce::var multiType (std::initializer_list<const char*> types, const juce::String& description)
        {
            auto p = obj();
            juce::Array<juce::var> t;
            for (const auto* type : types)
                t.add (juce::String (type));
            p->setProperty ("type", t);
            p->setProperty ("description", description);
            return juce::var (p.get());
        }

        juce::var objectProp (const juce::String& description)
        {
            return prop ("object", description);
        }

        const char* const toolNames[] = {
            "list_instruments", "list_effects", "list_styles", "create_project", "get_project", "set_project", "add_track", "set_track",
            "remove_track", "write_notes", "write_chords", "write_bass", "write_drums", "read_notes", "clear_bars", "copy_bars",
            "set_master", "import_audio", "render_mix", "render_stems", "render_status", "render_cancel",
            "write_automation", "read_automation", "clear_automation", "humanize_notes", "list_voices", "sing_lyrics"
        };
    }

    // =====================================================================================
    namespace compose_tools
    {
        bool isKnown (const juce::String& name)
        {
            for (const auto* n : toolNames)
                if (name == n)
                    return true;
            return false;
        }

        void addDefinitions (juce::Array<juce::var>& list)
        {
            const auto project = prop ("string", u ("Ruta completa de la carpeta del proyecto (la de create_project)."));
            const auto track = multiType ({ "integer", "string" }, u ("Pista: su número (desde 1, como en get_project) o su nombre."));
            const auto bar = prop ("integer", u ("Compás donde empieza (desde 1). Por defecto 1."));
            const auto beat = prop ("number", u ("Pulso dentro del compás donde empieza (desde 1; admite decimales). Por defecto 1."));
            const auto mode = enumProp ({ "replace", "merge" }, u ("replace (por defecto): sustituye lo que hubiera en ese tramo de la pista; merge: lo conserva y añade."));
            const auto humanize = prop ("number", u ("0..1: variaciones pequeñas de fuerza (y de tiempo, salvo en batería y rasgueos) para que no suene a máquina. Por defecto 0."));
            const auto seed = prop ("integer", u ("Semilla de las variaciones: la misma da siempre lo mismo. Por defecto 1."));
            const auto timingMs = prop ("number", u ("Hasta cuántos milisegundos se adelanta o se atrasa cada nota (0..60). Ninguna sale de su compás."));
            const auto velocityVariation = prop ("integer", u ("Hasta cuántos puntos sube o baja la fuerza de cada nota (0..64)."));
            const auto stepOffsets = objectProp (u ("Desplazamiento fijo en milisegundos por casilla del compás: {\"6\": -12, \"10\": -12, \"14\": -12}. Las casillas se cuentan desde 1 "
                                                    "(con 4 pasos por pulso, un 4/4 tiene 16); negativo se adelanta. De -100 a 100. Lo que se saldría de su compás se queda en la barra."));
            const auto withAutomation = [] (const juce::String& what)
            {
                return prop ("boolean", what + u (" Sin «tracks», también la del máster. Por defecto false: las curvas no se tocan y la respuesta avisa si las hay."));
            };
            const auto parameter = prop ("string", u ("Mando: volume, pan, mute, \"send:Nombre del bus\", o pedal y mando: \"peq.lpFreq\" (id del pedal y del mando, de list_effects) o "
                                                      "\"2.lpFreq\" (el segundo pedal de la cadena, si hay dos iguales). En el máster: volume o un pedal."));
            const auto automationTrack = multiType ({ "integer", "string" }, u ("Pista o bus (número o nombre), o \"master\" para el volumen general y los pedales del máster."));
            const auto waitForIt = prop ("boolean", u ("true: no responde hasta que termina (solo para canciones cortas o programas que esperan). Por defecto false."));
            const auto progression = prop ("string", u ("Acordes: \"Am F C G\" (uno por compás), \"Am | F G | C\" (barras: se reparten el compás), \"Am:2 F:2\" (pulsos), "
                                                       "% repite, N.C. silencio. Cifrado inglés (Am7, F#m7b5, Bb/D) o español (Lam, Sol7)."));
            const auto repeat = prop ("integer", u ("Veces que se repite la progresión (1..64). Por defecto 1."));
            const auto instrument = objectProp (u ("Instrumento: {\"source\":\"builtin\"} (incluido) o {\"source\":\"library\",\"name\":\"GeneralUser GS\",\"gm_program\":0} "
                                                   "(gm_program 0..127, o gm_name \"Electric Bass (finger)\", o preset con su número o nombre). Mira list_instruments."));
            const auto volume = prop ("number", u ("Volumen en dB (-60 = silencio, 0 = tal cual, máx. +3,5). Por defecto unos -2 dB."));
            const auto pan = prop ("number", u ("Panorama de -1 (izquierda) a 1 (derecha). 0 = centro."));
            const auto effects = arrayOf (objectProp (u ("{\"id\": id del pedal, \"params\": {mando: valor}, \"bypassed\": false, \"sidechain_track\": número o nombre de la pista que manda (solo pedal sidechain)}")),
                                          u ("Cadena de pedales que sustituye a la actual (en orden). [] la deja vacía. Mira list_effects."));
            const auto automation = arrayOf (objectProp (u ("{\"control\": \"volume\" | \"pan\" | \"mute\" | \"send\" (con \"bus\") | \"pedal\" (con \"effect\": posición en la cadena desde 1, y \"param\"), "
                                                            "\"points\": [{\"bar\": 1, \"beat\": 1, \"value\": -10, \"shape\": \"line\" | \"curve\" | \"step\"}]}. Volumen y envíos en dB (-60..+3,5), pan de -1 a 1, mute 0 o 1, pedales en la unidad del mando.")),
                                             u ("Curvas que mueven los mandos durante la canción. Sustituye la curva entera; points [] la quita. Para escribir solo un tramo, write_automation."));
            const auto tracks = arrayOf (multiType ({ "integer", "string" }, u ("Número o nombre de pista")), u ("Pistas a las que afecta. Por defecto todas."));

            list.add (tool ("list_instruments", u ("Instrumentos disponibles"),
                            u ("Instrumentos para las pistas MIDI: los incluidos (sintetizador y batería) y los SoundFont/SFZ de la biblioteca del programa, "
                               "con la lista General MIDI si hay un SoundFont. Con presets_of, los presets de un SoundFont o SFZ concreto."),
                            schema ({ { "presets_of", prop ("string", u ("Nombre o ubicación de un instrumento de la biblioteca para ver sus presets.")) } }, {}),
                            true, false));
            list.add (tool ("list_effects", u ("Pedales y presets"),
                            u ("Los pedales de efecto del programa (id, mandos con su rango) y los presets de fábrica por categoría (voz, guitarra, bajo, teclados, sidechain, máster). "
                               "Se usan en set_track y set_master."),
                            schema ({}, {}), true, false));
            list.add (tool ("list_styles", u ("Estilos de acompañamiento"),
                            u ("Estilos de acordes (write_chords), de bajo (write_bass), ritmos de batería de fábrica (write_drums), nombres de los instrumentos "
                               "de batería y la forma de escribir progresiones y patrones."),
                            schema ({}, {}), true, false));
            list.add (tool ("create_project", u ("Crear un proyecto"),
                            u ("Crea un proyecto vacío del Estudio en una carpeta NUEVA (se abre después en AudioMasterTool, en Estudio → Abrir). "
                               "Fija el tempo y el compás antes de escribir: cambiarlos luego reajusta las notas pero no el audio importado. "
                               "Flujo habitual: create_project → add_track → write_chords / write_bass / write_drums / write_notes → copy_bars para la estructura → "
                               "set_track y set_master para mezclar → render_mix → master_audio."),
                            schema ({ { "project", prop ("string", u ("Ruta completa de la carpeta nueva del proyecto (dentro de una carpeta permitida).")) },
                                      { "tempo", prop ("number", u ("Tempo en pulsos por minuto (30..300). Por defecto 100.")) },
                                      { "beats_per_bar", prop ("integer", u ("Pulsos por compás (1..12). Por defecto 4.")) },
                                      { "title", prop ("string", u ("Título de la canción.")) },
                                      { "artist", prop ("string", u ("Artista.")) },
                                      { "key", prop ("string", u ("Tonalidad (\"Am\", \"C\", \"F# minor\", \"Sol mayor\"): sirve para mostrar los grados de los acordes.")) } },
                                    { "project" }), false, false));
            list.add (tool ("get_project", u ("Ver el proyecto"),
                            u ("Tempo, compás, duración, datos de la canción (título, tonalidad, notas y letra) y cada pista: tipo, instrumento, volumen, "
                               "panorama, efectos y tomas con sus compases y número de notas."),
                            schema ({ { "project", project } }, { "project" }), true, false));
            list.add (tool ("set_project", u ("Cambiar el proyecto"),
                            u ("Cambia el tempo (las notas se mueven para seguir en sus compases; no se puede si hay audio importado), el compás, el volumen "
                               "general o los datos de la canción (title, artist, key, notes para apuntar la estructura o ideas, lyrics para la letra)."),
                            schema ({ { "project", project },
                                      { "tempo", prop ("number", u ("Tempo nuevo (30..300).")) },
                                      { "beats_per_bar", prop ("integer", u ("Pulsos por compás (1..12). No mueve las notas.")) },
                                      { "tempo_changes", arrayOf (objectProp (u ("{\"bar\": compás donde empieza (desde 2), \"tempo\": BPM, \"beats_per_bar\": pulsos}")),
                                                                  u ("Cambios de tempo o de compás dentro de la canción (sustituye a los que hubiera; [] los quita). Las notas siguen en sus pulsos.")) },
                                      { "master_volume_db", prop ("number", u ("Volumen general en dB (-60..+3,5).")) },
                                      { "title", prop ("string", u ("Título.")) },
                                      { "artist", prop ("string", u ("Artista.")) },
                                      { "key", prop ("string", u ("Tonalidad.")) },
                                      { "notes", prop ("string", u ("Notas libres (estructura, ideas...).")) },
                                      { "lyrics", prop ("string", u ("Letra de la canción.")) } },
                                    { "project" }), false, false));
            list.add (tool ("add_track", u ("Añadir una pista"),
                            u ("Pista nueva al final: midi (notas con un instrumento), drums (batería por el canal 10), audio (para grabar voces o "
                               "importar audio) o bus (suma lo que le manden otras pistas: un grupo o una reverb compartida; se usa con output y sends de set_track). Devuelve su número."),
                            schema ({ { "project", project },
                                      { "name", prop ("string", u ("Nombre de la pista (\"Piano\", \"Bajo\", \"Batería\", \"Voz\"...).")) },
                                      { "type", enumProp ({ "midi", "drums", "audio", "bus" }, u ("Tipo de pista. Por defecto midi.")) },
                                      { "instrument", instrument },
                                      { "volume_db", volume }, { "pan", pan } },
                                    { "project", "name" }), false, false));
            list.add (tool ("set_track", u ("Ajustar una pista"),
                            u ("Cambia nombre, volumen, panorama, silencio, solo, instrumento o efectos de una pista (preset de fábrica con effects_preset, "
                               "o una cadena propia con effects), su salida (a un bus), sus envíos y su automatización. Al cambiar la cadena, la automatización de los pedales "
                               "que siguen se conserva; la de los que se quitan se pierde y la respuesta lo dice (removed_automation)."),
                            schema ({ { "project", project }, { "track", track },
                                      { "name", prop ("string", u ("Nombre nuevo.")) },
                                      { "volume_db", volume }, { "pan", pan },
                                      { "mute", prop ("boolean", u ("Silenciar.")) },
                                      { "solo", prop ("boolean", u ("Solo.")) },
                                      { "instrument", instrument },
                                      { "effects_preset", prop ("string", u ("Nombre de un preset de fábrica (list_effects), p. ej. \"Bajo con pegada\".")) },
                                      { "effects", effects },
                                      { "output", multiType ({ "string", "integer" }, u ("Por dónde sale: \"master\" o el nombre o número de un bus.")) },
                                      { "sends", arrayOf (objectProp (u ("{\"bus\": nombre o número, \"level_db\": -6, \"pre_fader\": false}")),
                                                          u ("Copias que se mandan a buses, además de su salida (sustituye a las que hubiera; [] las quita). Lo normal para compartir una reverb: su bus con la reverb a mezcla 1.")) },
                                      { "automation", automation } },
                                    { "project", "track" }), false, false));
            list.add (tool ("remove_track", u ("Quitar una pista"),
                            u ("Quita una pista y todo lo que tiene (las siguientes bajan un número). Se puede deshacer en el programa mientras siga abierto el proyecto."),
                            schema ({ { "project", project }, { "track", track } }, { "project", "track" }), false, true));
            list.add (tool ("write_notes", u ("Escribir notas"),
                            u ("Escribe notas (melodía, frases, armonía a mano) en una pista MIDI desde un compás. Los tiempos van en pulsos desde ese "
                               "compás: start 0 = el principio, 1 = el segundo pulso, 0.5 = la corchea siguiente. El tramo ocupa compases enteros "
                               "(o length_beats) y por defecto sustituye lo que hubiera en él."),
                            schema ({ { "project", project }, { "track", track }, { "bar", bar }, { "beat", beat },
                                      { "notes", arrayOf (objectProp (u ("{\"pitch\": \"C4\" o 60, \"start\": pulsos, \"length\": pulsos, \"velocity\": 1..127 (por defecto 100)}")),
                                                          u ("Notas. Do central = C4 = 60.")) },
                                      { "length_beats", prop ("number", u ("Largo del tramo en pulsos. Por defecto, compases enteros hasta la última nota.")) },
                                      { "mode", mode }, { "humanize", humanize }, { "seed", seed },
                                      { "timing_ms", timingMs }, { "velocity_variation", velocityVariation }, { "step_offsets_ms", stepOffsets },
                                      { "steps_per_beat", prop ("integer", u ("Casillas por pulso para step_offsets_ms: 1..8. Por defecto 4 (semicorcheas).")) } },
                                    { "project", "track", "notes" }), false, false));
            list.add (tool ("write_chords", u ("Escribir acordes"),
                            u ("Convierte una progresión de acordes en notas con un estilo (bloque, colchón, corcheas, contratiempo, arpegios, rasgueo, balada), "
                               "enlazando las voces. Devuelve los acordes entendidos (con el grado si la canción tiene tonalidad)."),
                            schema ({ { "project", project }, { "track", track }, { "bar", bar }, { "beat", beat },
                                      { "progression", progression }, { "repeat", repeat },
                                      { "style", enumProp ({ "block", "pad", "pulse", "offbeat", "arpeggio", "arpeggio_updown", "strum", "ballad" },
                                                           u ("Estilo (list_styles los explica). Por defecto block.")) },
                                      { "centre", multiType ({ "string", "integer" }, u ("Altura media de los acordes (C2..C7). Por defecto C4.")) },
                                      { "velocity", prop ("integer", u ("Fuerza 1..127. Por defecto 90.")) },
                                      { "with_bass", prop ("boolean", u ("Añadir la fundamental una octava por debajo. Por defecto false.")) },
                                      { "mode", mode }, { "humanize", humanize }, { "seed", seed } },
                                    { "project", "track", "progression" }), false, false));
            list.add (tool ("write_bass", u ("Escribir el bajo"),
                            u ("Línea de bajo sobre una progresión de acordes (en los acordes con barra toca el bajo indicado)."),
                            schema ({ { "project", project }, { "track", track }, { "bar", bar }, { "beat", beat },
                                      { "progression", progression }, { "repeat", repeat },
                                      { "style", enumProp ({ "whole", "root", "eighths", "root_fifth", "octaves", "walking", "syncopated" },
                                                           u ("Estilo (list_styles los explica). Por defecto root.")) },
                                      { "lowest", multiType ({ "string", "integer" }, u ("Nota más grave del registro (por defecto E1 = 28; la fundamental va de ahí a una octava más).")) },
                                      { "velocity", prop ("integer", u ("Fuerza 1..127. Por defecto 100.")) },
                                      { "mode", mode }, { "humanize", humanize }, { "seed", seed } },
                                    { "project", "track", "progression" }), false, false));
            list.add (tool ("write_drums", u ("Escribir la batería"),
                            u ("Batería durante varios compases con un ritmo de fábrica (rhythm, mira list_styles) o un patrón propio (pattern: "
                               "{\"kick\":\"x...x...x...x...\",\"snare\":\"....x.......x...\",\"hihat\":\"x.x.x.x.x.x.x.x.\"}). "
                               "fill pone un redoble al final y crash un platillo al principio (para empezar o cerrar secciones)."),
                            schema ({ { "project", project }, { "track", track }, { "bar", bar }, { "beat", beat },
                                      { "bars", prop ("integer", u ("Compases que se escriben (el patrón se repite). Por defecto, lo que dura el patrón.")) },
                                      { "rhythm", prop ("string", u ("Nombre de un ritmo de fábrica (\"Pop\", \"Rock básico\", \"Bossa nova\"...).")) },
                                      { "pattern", objectProp (u ("{instrumento: pasos}. x normal, X acento, o suave, . nada. Pasos por compás = beats_per_bar × steps_per_beat.")) },
                                      { "steps_per_beat", prop ("integer", u ("Pasos por pulso del patrón propio: 1, 2, 3, 4 (semicorcheas, por defecto), 6 u 8.")) },
                                      { "swing", prop ("integer", u ("50 = recto, 58 ligero, 66 ternario (solo rejillas pares).")) },
                                      { "fill", prop ("boolean", u ("Redoble en los dos últimos pulsos.")) },
                                      { "crash", prop ("boolean", u ("Platillo en el primer golpe.")) },
                                      { "mode", mode }, { "humanize", humanize }, { "seed", seed },
                                      { "timing_ms", timingMs }, { "velocity_variation", velocityVariation }, { "step_offsets_ms", stepOffsets } },
                                    { "project", "track" }), false, false));
            list.add (tool ("humanize_notes", u ("Humanizar notas escritas"),
                            u ("Varía el tiempo y la fuerza de notas que ya están escritas, por pistas y compases, sin perder ni repetir ninguna. Se puede dejar fuera "
                               "algún instrumento (exclude: [\"kick\"]). Cada llamada varía lo que haya en ese momento: repetirla suma variaciones."),
                            schema ({ { "project", project },
                                      { "tracks", arrayOf (multiType ({ "integer", "string" }, u ("Número o nombre de pista.")), u ("Pistas MIDI o de batería. Sin este argumento, todas.")) },
                                      { "from_bar", prop ("integer", u ("Primer compás. Por defecto 1.")) },
                                      { "bars", prop ("integer", u ("Cuántos compases. Por defecto, hasta el final.")) },
                                      { "timing_ms", timingMs }, { "velocity_variation", velocityVariation }, { "step_offsets_ms", stepOffsets },
                                      { "steps_per_beat", prop ("integer", u ("Casillas por pulso para step_offsets_ms: 1..8. Por defecto 4 (semicorcheas).")) },
                                      { "exclude", arrayOf (multiType ({ "integer", "string" }, u ("Instrumento de batería (kick, snare, hihat...) o nota (36, \"C2\").")),
                                                            u ("Notas que no se tocan. kick incluye los dos bombos (35 y 36) y snare las dos cajas (38 y 40).")) },
                                      { "snap_early_ms", prop ("number", u ("Las notas que caen menos de estos milisegundos antes de una barra pasan a su compás (0..60). "
                                                                             "Arregla las que versiones antiguas adelantaban al compás anterior. Por defecto 0.")) },
                                      { "seed", seed } },
                                    { "project" }), false, false));
            list.add (tool ("read_notes", u ("Leer notas"),
                            u ("Las notas que suenan en una pista MIDI (compás, pulso, nota, duración y fuerza), para revisar o rehacer una parte."),
                            schema ({ { "project", project }, { "track", track },
                                      { "from_bar", prop ("integer", u ("Desde este compás (por defecto 1).")) },
                                      { "bars", prop ("integer", u ("Cuántos compases (por defecto hasta el final).")) } },
                                    { "project", "track" }), true, false));
            list.add (tool ("clear_bars", u ("Borrar compases"),
                            u ("Deja en silencio unos compases de las pistas indicadas (o de todas). No mueve lo de después."),
                            schema ({ { "project", project },
                                      { "from_bar", prop ("integer", u ("Primer compás.")) },
                                      { "bars", prop ("integer", u ("Cuántos compases.")) },
                                      { "tracks", tracks },
                                      { "automation", withAutomation (u ("Borrar también la automatización de esos compases.")) } },
                                    { "project", "from_bar", "bars" }), false, true));
            list.add (tool ("copy_bars", u ("Copiar compases"),
                            u ("Copia unos compases (de todas las pistas o de las indicadas) a otro sitio, sustituyendo lo que hubiera: para repetir "
                               "estribillos, estrofas o bucles. times lo pega varias veces seguidas."),
                            schema ({ { "project", project },
                                      { "from_bar", prop ("integer", u ("Primer compás a copiar.")) },
                                      { "bars", prop ("integer", u ("Cuántos compases.")) },
                                      { "to_bar", prop ("integer", u ("Compás de destino.")) },
                                      { "times", prop ("integer", u ("Veces seguidas (1..64). Por defecto 1.")) },
                                      { "tracks", tracks },
                                      { "automation", withAutomation (u ("Copiar también la automatización (sustituye a la que hubiera en el destino).")) } },
                                    { "project", "from_bar", "bars", "to_bar" }), false, false));
            list.add (tool ("set_master", u ("Ajustar el máster"),
                            u ("Cadena de efectos de la mezcla completa (preset de fábrica o pedales propios) y volumen general."),
                            schema ({ { "project", project },
                                      { "preset", prop ("string", u ("Preset de fábrica (list_effects; los de categoría Máster).")) },
                                      { "effects", effects },
                                      { "automation", automation },
                                      { "volume_db", prop ("number", u ("Volumen general en dB (-60..+3,5).")) } },
                                    { "project" }), false, false));
            list.add (tool ("import_audio", u ("Importar audio"),
                            u ("Importa un archivo de audio (p. ej. una voz grabada) a una pista de audio, desde un compás. Se copia dentro del proyecto."),
                            schema ({ { "project", project },
                                      { "path", prop ("string", u ("Ruta completa del archivo de audio.")) },
                                      { "track", track },
                                      { "name", prop ("string", u ("Nombre de la pista nueva si no se indica track.")) },
                                      { "bar", bar }, { "beat", beat } },
                                    { "project", "path" }), false, false));
            const auto automationPoint = objectProp (u ("{\"start\": pulsos desde el compás inicial (0 = su principio), \"value\": valor, \"shape\": \"line\" | \"curve\" | \"step\", \"bend\": -1..1}. "
                                                        "En vez de start valen bar y beat, contados en la canción."));
            list.add (tool ("write_automation", u ("Escribir automatización"),
                            u ("Mueve un mando durante la canción: volumen, panorama, envíos, cualquier mando de un pedal o el volumen general. Los puntos van por compases y pulsos "
                               "y siguen en su sitio si cambia el tempo. Volumen y envíos en dB (-60..+3,5), panorama -1..1, mute 0 o 1, pedales en la unidad del mando. "
                               "shape dice cómo se va al punto siguiente: line recta (en octavas si es una frecuencia), curve doblada (en volumen y sin bend, recta en dB: un fundido "
                               "parejo), step se queda y salta. Sustituye lo que hubiera entre el primer punto y el último; antes y después no quita nada."),
                            schema ({ { "project", project }, { "track", automationTrack }, { "parameter", parameter }, { "bar", bar },
                                      { "points", arrayOf (automationPoint, u ("Puntos de la curva (hasta 500 por llamada).")) } },
                                    { "project", "track", "parameter", "points" }), false, false));
            list.add (tool ("read_automation", u ("Leer automatización"),
                            u ("Las curvas de una pista, del máster o de todo el proyecto, con sus puntos (compás, pulso, valor y forma). Con un tramo de compases dice también "
                               "cuánto vale el mando al entrar y al salir."),
                            schema ({ { "project", project }, { "track", automationTrack }, { "parameter", parameter },
                                      { "from_bar", prop ("integer", u ("Desde este compás (por defecto 1).")) },
                                      { "bars", prop ("integer", u ("Cuántos compases (por defecto hasta el final).")) } },
                                    { "project" }), true, false));
            list.add (tool ("clear_automation", u ("Borrar automatización"),
                            u ("Quita la automatización de un mando (o de todos los de la pista si no se indica parameter), entera o en unos compases. Al quitar un tramo, la curva "
                               "queda recta entre sus dos extremos y no cambia fuera. Sin curva, el mando vuelve a su valor fijo."),
                            schema ({ { "project", project }, { "track", automationTrack }, { "parameter", parameter },
                                      { "from_bar", prop ("integer", u ("Primer compás. Sin él, toda la curva.")) },
                                      { "bars", prop ("integer", u ("Cuántos compases. Por defecto, hasta el final.")) } },
                                    { "project", "track" }), false, true));
            list.add (tool ("render_mix", u ("Exportar la mezcla"),
                            u ("Mezcla todo el proyecto (sin metrónomo, con la cola de reverb) en un WAV de 24 bits NUEVO. Se hace en segundo plano con el proyecto tal como está ahora: "
                               "responde al momento con un identificador (job) y el resultado se pide con render_status; mientras, se puede seguir componiendo. Con normalize_lufs ajusta "
                               "la sonoridad con un limitador de pico real (sin cambiar el sonido de la mezcla) y dice cuánto ha tenido que limitar. Después se puede usar analyze_audio para comprobarla y master_audio para masterizarla."),
                            schema ({ { "project", project },
                                      { "output", prop ("string", u ("Ruta completa del .wav nuevo (dentro de una carpeta permitida).")) },
                                      { "normalize_lufs", prop ("number", u ("Sonoridad objetivo (-30..-5 LUFS). Sin él, la mezcla tal cual.")) },
                                      { "ceiling_dbtp", prop ("number", u ("Techo de picos al normalizar (-6..0 dBTP). Por defecto -1.")) },
                                      { "wait", waitForIt } },
                                    { "project", "output" }), false, false));
            list.add (tool ("render_stems", u ("Exportar pistas por separado"),
                            u ("Exporta la canción en varios WAV (32 bits en coma flotante, 48 kHz) que empiezan todos en el segundo 0 y duran lo mismo. Sin tracks ni groups, uno por cada salida al "
                               "máster (pistas sueltas y buses): sumados dan la mezcla antes del máster. Con tracks, uno por pista; con groups, uno por grupo: lo que se oiría "
                               "dejándolas en solo, con sus buses y envíos. En segundo plano, como render_mix."),
                            schema ({ { "project", project },
                                      { "folder", prop ("string", u ("Ruta completa de la carpeta NUEVA donde van (dentro de una carpeta permitida).")) },
                                      { "tracks", arrayOf (multiType ({ "integer", "string" }, u ("Número o nombre de pista.")), u ("Un archivo por cada una de estas pistas.")) },
                                      { "groups", arrayOf (objectProp (u ("{\"name\": \"Ritmo\", \"tracks\": [\"Batería\", \"Bajo\"]}")), u ("Un archivo por grupo de pistas.")) },
                                      { "through_master", prop ("boolean", u ("Pasar cada archivo por los pedales y el volumen del máster. Por defecto false.")) },
                                      { "wait", waitForIt } },
                                    { "project", "folder" }), false, false));
            list.add (tool ("list_voices", u ("Voces para cantar"),
                            u ("Voz que puede cantar una letra con sing_lyrics: si está instalada, idiomas, tesitura, y el crédito que hay que poner al publicar la canción."),
                            schema ({}, {}), true, false));

            list.add (tool ("sing_lyrics", u ("Cantar una letra"),
                            u ("Una voz de IA canta la letra con la melodía de una pista MIDI, y la deja como audio en una pista del proyecto, en su sitio. Cada sílaba va en una nota, en orden: "
                               "escribe la melodía con una nota por sílaba (write_notes) y comprueba el reparto con preview antes de cantar. En la letra: «_» detrás de una sílaba la alarga a la nota "
                               "siguiente; «te~amo» junta dos vocales en una nota; «su-a-ve» obliga a separar; «[es/l es/a]» da los fonemas de una sílaba. Canta por partes (from_bar y bars: "
                               "estrofa, estribillo...) y vuelve a cantar una parte para sustituirla. Es lento: trabaja en segundo plano y responde con un job para render_status. "
                               "Después trata la pista como cualquier voz: pedales con set_track (compresor, reverb...)."),
                            schema ({ { "project", project },
                                      { "track", multiType ({ "integer", "string" }, u ("Pista MIDI con la melodía: su número o su nombre. De los acordes solo se canta la nota más aguda.")) },
                                      { "lyrics", prop ("string", u ("Letra. Los signos de puntuación y los saltos de línea no cuentan.")) },
                                      { "language", enumProp ({ "es", "es-419", "en" }, u ("es: español de España; es-419: con seseo; en: inglés. Por defecto es.")) },
                                      { "from_bar", prop ("integer", u ("Primer compás que se canta. Por defecto 1.")) },
                                      { "bars", prop ("integer", u ("Cuántos compases. Por defecto, hasta el final de la melodía.")) },
                                      { "vocal_track", multiType ({ "integer", "string" }, u ("Pista de audio donde se pone (si no hay ninguna con ese nombre, se crea). Por defecto «Voz». Usa otra para coros o segundas voces.")) },
                                      { "transpose", prop ("integer", u ("Semitonos que se sube o baja la melodía al cantarla (12 = una octava). Su tesitura va de C3 a G5.")) },
                                      { "expression", prop ("number", u ("0..100: vibrato y portamentos. Por defecto 100.")) },
                                      { "breath", prop ("number", u ("-100..100: aire en la voz. Por defecto 0.")) },
                                      { "tension", prop ("number", u ("-100 (suave) .. 100 (con fuerza). Por defecto 0.")) },
                                      { "gender", prop ("number", u ("-100 (más aniñada) .. 100 (más grave). Unos 40 dan una voz de chico. Por defecto 0.")) },
                                      { "draft", prop ("boolean", u ("true: borrador más rápido y con peor timbre, para probar.")) },
                                      { "preview", prop ("boolean", u ("true: no canta; enseña qué sílaba va en cada nota y si sobra o falta letra.")) },
                                      { "wait", prop ("boolean", u ("true: no responde hasta terminar (la petición puede caducar). Por defecto false.")) } },
                                    { "project", "track", "lyrics" }), false, false));

            list.add (tool ("render_status", u ("Cómo va una exportación"),
                            u ("Estado de una exportación: queued (en cola), running (con progress de 0 a 1 y remaining_s), done (con result), error o cancelled. Sin job, todas las de esta "
                               "sesión. Con wait_s espera a que termine, como mucho ese tiempo: mejor que preguntar muchas veces seguidas."),
                            schema ({ { "job", prop ("string", u ("Identificador que devolvió render_mix o render_stems.")) },
                                      { "wait_s", prop ("number", u ("Segundos que espera como mucho (0..25). Por defecto 0.")) } }, {}), true, false));
            list.add (tool ("render_cancel", u ("Cancelar una exportación"),
                            u ("Para una exportación (o la quita de la cola) y borra lo que llevara escrito."),
                            schema ({ { "job", prop ("string", u ("Identificador que devolvió render_mix o render_stems.")) } }, { "job" }), false, true));
        }

        ToolOutcome call (const juce::String& name, const juce::var& args, const ToolContext& ctx, const Progress& progress)
        {
            // Lo que se ha terminado de cantar entra en su proyecto antes de atender cualquier orden
            if (ctx.compose != nullptr && ctx.jobs != nullptr)
                settleVocals (*ctx.compose->impl, *ctx.jobs);
            if (name == "list_voices")      return listVoices (args, ctx);
            if (name == "sing_lyrics")      return singLyrics (args, ctx, progress);
            if (name == "list_instruments") return listInstruments (args, ctx);
            if (name == "list_effects")     return listEffects (args);
            if (name == "list_styles")      return listStyles (args);
            if (name == "create_project")   return createProject (args, ctx);
            if (name == "get_project")      return getProject (args, ctx);
            if (name == "set_project")      return setProject (args, ctx);
            if (name == "add_track")        return addTrack (args, ctx);
            if (name == "set_track")        return setTrack (args, ctx);
            if (name == "remove_track")     return removeTrack (args, ctx);
            if (name == "write_notes")      return writeNotesTool (args, ctx);
            if (name == "write_chords")     return writeChordsTool (args, ctx);
            if (name == "write_bass")       return writeBassTool (args, ctx);
            if (name == "write_drums")      return writeDrumsTool (args, ctx);
            if (name == "read_notes")       return readNotesTool (args, ctx);
            if (name == "clear_bars")       return clearBars (args, ctx);
            if (name == "copy_bars")        return copyBars (args, ctx);
            if (name == "set_master")       return setMaster (args, ctx);
            if (name == "import_audio")     return importAudioTool (args, ctx);
            if (name == "render_mix")       return renderMix (args, ctx, progress);
            if (name == "render_stems")     return renderStems (args, ctx, progress);
            if (name == "render_status")    return renderStatus (args, ctx, progress);
            if (name == "render_cancel")    return renderCancel (args, ctx);
            if (name == "write_automation") return writeAutomationTool (args, ctx);
            if (name == "read_automation")  return readAutomationTool (args, ctx);
            if (name == "clear_automation") return clearAutomationTool (args, ctx);
            if (name == "humanize_notes")   return humanizeNotesTool (args, ctx);
            return fail (u ("Herramienta desconocida: ") + name);
        }

        void finishPending (const ToolContext& ctx)
        {
            if (ctx.compose != nullptr && ctx.jobs != nullptr)
                settleVocals (*ctx.compose->impl, *ctx.jobs);
        }
    }
}
