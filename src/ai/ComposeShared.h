#pragma once

#include "ai/BackgroundJobs.h"
#include "ai/ComposeTools.h"
#include "ai/ToolSupport.h"
#include "compose/Composer.h"
#include "generation/MusicGenerator.h"
#include "library/LibraryIndex.h"
#include "singing/VocalTake.h"
#include "studio/StudioEngine.h"

#include <map>
#include <optional>
#include <vector>

/**
    Lo que comparten las herramientas de componer (ComposeTools.cpp), de editar (EditTools.cpp) y de medir y revisar
    (MixTools.cpp): el proyecto abierto, los argumentos comunes y cómo se leen y se escriben las notas.
*/
namespace amt::ai
{
    /** El proyecto tal como estaba antes o después de una orden: project.xml y cancion.json. */
    struct ProjectText
    {
        juce::String project, song;
        bool operator== (const ProjectText& o) const { return project == o.project && song == o.song; }
        bool operator!= (const ProjectText& o) const { return ! (*this == o); }
    };

    struct ComposeSession::Impl
    {
        std::unique_ptr<studio::StudioEngine> engine;
        juce::File folder;
        std::size_t stamp = 0;
        juce::File libraryFile;
        juce::Array<juce::File> allowedFolders;      // además de la biblioteca, se pueden usar los instrumentos de estas carpetas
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
            bool muted = false;                 // las tomas de más nacen en silencio
        };
        std::vector<PendingVocal> vocals;
        std::shared_ptr<singing::Singer> singer = std::make_shared<singing::Singer>();     // modelos cargados: solo lo usa el trabajo en marcha

        /** Música que se está generando en segundo plano: igual que las voces, la pone en el proyecto el hilo de las herramientas. */
        struct PendingMusic
        {
            juce::String job;
            juce::File folder;
            juce::String trackName;
            std::int64_t position = 0;
            std::vector<int> sourceIds;         // Track::id de las pistas de origen
            bool muteSources = false;
            generation::MusicRequest request;   // sin el audio de la fuente
            const generation::MusicModel* model = nullptr;
            std::shared_ptr<std::vector<generation::MusicTake>> takes;
        };
        std::vector<PendingMusic> music;

        juce::StringArray notices;     // avisos al abrir (instrumentos que faltan...) para la siguiente respuesta

        /** Dentro de un batch o de una simulación: save() no escribe; guarda (o lo tira) quien la empezó. */
        bool holdSaves = false;

        /** Un cambio que se puede deshacer con «undo»: cómo estaba el proyecto antes y cómo quedó. */
        struct Step
        {
            juce::String description;
            ProjectText before, after;
        };
        struct History { std::vector<Step> undo, redo; };
        std::map<juce::String, History> history;     // por carpeta de proyecto
        static constexpr std::size_t maxHistory = 60;

        static std::size_t stampOf (const juce::File& projectFolder);
        studio::StudioEngine& ensure();
        juce::String open (const juce::File& projectFolder);
        juce::String create (const juce::File& projectFolder, double tempo, int beatsPerBar);
        juce::String save();

        static ProjectText read (const juce::File& projectFolder);
        /** Vuelve a dejar los dos archivos así (el proyecto se reabre en la siguiente orden). */
        juce::String write (const juce::File& projectFolder, const ProjectText& text);
        /** Apunta el cambio si de verdad ha cambiado algo. */
        void remember (const juce::File& projectFolder, const juce::String& description, const ProjectText& before);
    };

    namespace shared
    {
        using namespace support;

        constexpr double engineRate = 48000.0;      // el motor sin tarjeta trabaja a 48 kHz
        constexpr int maxBar = 9999;

        std::vector<library::LibraryEntry> libraryInstruments (const juce::File& libraryFile);
        juce::String str (const std::string& s);
        juce::String readable (const std::string& s);
        std::unique_ptr<instruments::Instrument> loadLibraryInstrument (const library::LibraryEntry& entry, juce::String& error);

        /** Una sección de la canción (set_sections). 'bars' 0: hasta la siguiente. */
        struct Section
        {
            juce::String name;
            int bar = 1, bars = 0;
            std::optional<double> energy;       // 0..10
        };
        struct SongInfo
        {
            juce::String title, artist, key, notes, lyrics;
            std::vector<Section> sections;      // en orden de compás
        };
        SongInfo readSongInfo (const juce::File& folder);
        juce::String writeSongInfo (const juce::File& folder, const SongInfo& info);
        std::optional<theory::Key> parseKey (const juce::String& text);
        juce::Array<juce::var> sectionsVar (const std::vector<Section>& sections, int lastBar);
        /** Compases que dura cada sección ('lastBar': el último de la canción). */
        int barsOf (const std::vector<Section>& sections, std::size_t index, int lastBar);

        /** Un motor sin tarjeta, que carga los instrumentos de la biblioteca y los de las carpetas permitidas. */
        void prepareEngine (studio::StudioEngine& engine, std::function<juce::File()> libraryFile, std::function<juce::Array<juce::File>()> allowedFolders);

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
            /** El último compás en el que hay algo (0: vacío). */
            int lastBar() const;
            /** Un cambio hecho a medias: la próxima llamada vuelve a leer el proyecto del disco. */
            ToolOutcome discard (const juce::String& error) { session.stamp = 0; return fail (error); }
        };

        juce::String checkProjectFolder (const ToolContext& ctx, const juce::String& path, bool write, juce::File& out);

        /** Sesión de la llamada: la del servidor (se mantiene abierta) o una de usar y tirar. */
        struct SessionHolder
        {
            std::shared_ptr<ComposeSession> session;
            explicit SessionHolder (const ToolContext& ctx);
            ComposeSession::Impl& impl() { return *session->impl; }
        };
        std::optional<Project> openProject (SessionHolder& holder, const ToolContext& ctx, const juce::var& args, bool write, juce::String& error);

        std::optional<int> integer (const juce::var& args, const char* key, int lo, int hi, juce::String& error);
        int trackIndex (const studio::StudioEngine& e, const juce::var& args, const char* key, juce::String& error);
        std::vector<int> trackList (const studio::StudioEngine& e, const juce::var& args, juce::String& error);
        bool isMidiTrack (const studio::StudioEngine& e, int index);
        juce::String trackType (const studio::StudioEngine& e, int index);
        double toDb (float linear);
        float fromDb (double db);
        /** dB para una respuesta: el silencio es -60, igual que se escribe. */
        juce::var dbVar (float linear);
        std::optional<double> startBeat (const Project& p, const juce::var& args, juce::String& error);

        std::vector<compose::Note> soundingNotes (const Project& p, int index, double fromBeat, double toBeat);
        /** Controladores que suenan en [fromBeat, toBeat); el tiempo, en pulsos desde fromBeat. Con el valor de entrada si viene de antes. */
        std::vector<compose::Control> soundingControls (const Project& p, int index, double fromBeat, double toBeat);

        /**
            Alarga [lo, hi) de barra a barra hasta que ninguna nota de 'all' (pulsos de la canción) cruce sus bordes: así,
            al reescribir el tramo, ninguna queda cortada.
        */
        void growToWholeNotes (const Project& p, const std::vector<compose::Note>& all, double& lo, double& hi);

        struct WriteResult
        {
            int written = 0, dropped = 0;
            int removed = 0;                         // notas que había en el tramo y ya no están
            double startBeat = 0.0, lengthBeats = 0.0;
        };
        /** Qué se hace con los controladores del tramo. */
        struct ControlChange
        {
            bool keep = true;                        // los que hubiera se quedan
            std::vector<compose::Control> add {};    // y se añaden estos (sustituyen a los del mismo número)
        };
        juce::String writeNotes (Project& p, int index, double start, std::vector<compose::Note> notes, double lengthBeats, bool merge,
                                 const juce::String& description, WriteResult& result, const ControlChange& controls = { false, {} });
        juce::var writeResultVar (const Project& p, int index, const WriteResult& r);
        ToolOutcome finish (Project& p, juce::DynamicObject::Ptr o, const juce::String& summary);
        compose::BarGrid barGrid (const Project& p, double origin);

        /** El proyecto tal como está guardado, para calcularlo aparte mientras se sigue componiendo. */
        struct RenderSource
        {
            juce::File folder, libraryFile;
            juce::Array<juce::File> allowedFolders;
            juce::String xml;
            juce::String open (studio::StudioEngine& engine, juce::StringArray& warnings) const;
        };
        std::optional<RenderSource> renderSource (const Project& p, const ToolContext& ctx, juce::String& error);
        void addWarnings (juce::DynamicObject& o, const juce::StringArray& list);
        ToolOutcome launch (const ToolContext& ctx, bool wait, juce::DynamicObject::Ptr request, const juce::File& output, BackgroundJobs::Work work,
                            const Progress& progress, const char* kind = "render");
        juce::String vocalsPending (const Project& p);
        juce::var jobVar (const BackgroundJobs::Status& s);
        /** "from_bar" y "bars" en muestras (los dos faltan: toda la canción). */
        std::optional<studio::StudioEngine::RenderRange> rangeArgs (const Project& p, const juce::var& args, juce::String& error);

        // --- Esquemas ------------------------------------------------------------------------------------
        juce::var arrayOf (const juce::var& items, const juce::String& description);
        juce::var multiType (std::initializer_list<const char*> types, const juce::String& description);
        juce::var objectProp (const juce::String& description);
        /** Compás: un número o el nombre de una sección («Estribillo 2»). */
        juce::var barProp (const juce::String& description);

        // --- Herramientas de otros archivos ------------------------------------------------------------------
        ToolOutcome editNotesTool (const juce::var& args, const ToolContext& ctx);
        ToolOutcome writeControlsTool (const juce::var& args, const ToolContext& ctx);
        ToolOutcome editClipTool (const juce::var& args, const ToolContext& ctx);
        ToolOutcome duplicateProjectTool (const juce::var& args, const ToolContext& ctx);
        ToolOutcome undoTool (const juce::var& args, const ToolContext& ctx);
        ToolOutcome setSectionsTool (const juce::var& args, const ToolContext& ctx);
        ToolOutcome scanLibraryTool (const juce::var& args, const ToolContext& ctx);
        ToolOutcome batchTool (const juce::var& args, const ToolContext& ctx, const Progress& progress);
        void addEditDefinitions (juce::Array<juce::var>& list);

        ToolOutcome measureMixTool (const juce::var& args, const ToolContext& ctx, const Progress& progress);
        ToolOutcome compareAudioTool (const juce::var& args, const ToolContext& ctx, const Progress& progress);
        ToolOutcome checkSongTool (const juce::var& args, const ToolContext& ctx);
        void addMixDefinitions (juce::Array<juce::var>& list);

        ToolOutcome listMusicModelsTool (const juce::var& args, const ToolContext& ctx);
        ToolOutcome generateMusicTool (const juce::var& args, const ToolContext& ctx, const Progress& progress);
        /** Pone en sus proyectos la música ya generada (hilo de las herramientas) y olvida la que falló o se canceló. */
        void settleMusic (ComposeSession::Impl& session, BackgroundJobs& jobs);
        juce::String musicPending (const Project& p);
        void addGenerateDefinitions (juce::Array<juce::var>& list);

        /** Ajusta el audio de las tomas de una pista a un tempo nuevo sin cambiar el tono. Vacío si ha ido bien. */
        juce::String stretchTrackAudio (Project& p, int index, const studio::TempoMap& from, const studio::TempoMap& to);
    }
}
