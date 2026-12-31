#pragma once

#include "core/RtPublisher.h"
#include "core/WorkerPool.h"
#include "dsp/DelayLine.h"
#include "dsp/Loudness.h"
#include "dsp/StereoTap.h"
#include "fx/EffectChain.h"
#include "instruments/InstrumentHost.h"
#include "midi/ClockOut.h"
#include "midi/MidiCapture.h"
#include "midi/MidiEventQueue.h"
#include "midi/MidiSink.h"
#include "studio/SongPlace.h"
#include "studio/StripSilence.h"
#include "studio/AudioClip.h"
#include "studio/Automation.h"
#include "studio/MidiEffects.h"
#include "studio/TempoMap.h"
#include "studio/DiskStreamer.h"
#include "studio/Timeline.h"
#include "studio/TrackSet.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <thread>
#include <tuple>
#include <vector>

namespace amt::studio
{
    enum class TrackSource
    {
        none,         // solo reproduce sus tomas
        input,        // entrada de audio (micrófono, guitarra, línea...)
        instrument,   // el instrumento virtual (teclado MIDI o en pantalla), grabado como audio
        drums,        // la caja de ritmos
        midi,         // notas MIDI con su propio instrumento (se editan en el piano roll)
        bus,          // no tiene tomas: suma las pistas que salen por él o le mandan un envío
        folder,       // carpeta: ni tomas ni señal; su volumen, su silencio y su solo valen para lo que lleva dentro
        system,       // lo que suena en el ordenador (un vídeo...), sin lo que toca este programa (core/SystemAudio.h)
        vca           // solo un mando: su volumen, su silencio y su solo valen para las pistas que lo siguen
    };

    /** Qué instrumento suena en una pista MIDI (para guardarlo y volver a cargarlo). */
    struct InstrumentRef
    {
        juce::String kind = "builtin";   // "builtin", "builtin-drums" o el tipo de la biblioteca (número)
        juce::String location;           // ruta completa (o portátil, si aquí falta: library/PortablePath) o identificador del plugin
        juce::String name;
        int program = -1;
        int drumKit = -1;                // programa del banco 128 de un SoundFont, en una pista de batería (-1: el que traiga puesto)
        float gainDb = 0.0f;             // para que todos los instrumentos suenen a un volumen parecido
    };

    /**
        Instrumento propio de una pista MIDI. Las instantáneas de deshacer comparten el objeto: poner otro
        instrumento crea uno nuevo, y así el de antes vuelve entero, con sus ajustes.
    */
    struct MidiInstrument
    {
        MidiInstrument();

        instruments::InstrumentHost host;
        InstrumentRef ref;
        std::atomic<bool> drumChannel { false };      // canal 10 (batería General MIDI)
        midi::MidiEventQueue notes { 512 };            // notas de la interfaz (piano roll, teclado)
        juce::MemoryBlock pendingState;                // estado del plugin a restaurar al cargarlo
        bool missing = false;                          // no se ha podido cargar: suena el incluido
        bool parked = false;                           // solo en el historial y sin cargar (sus ajustes, en pendingState)

        // Solo hilo de audio
        juce::MidiBuffer buffer;
        juce::MidiBuffer effected;                     // lo que sale de los efectos MIDI
        std::vector<EffectMidi> effectInput;           // reservado al crearla
        MidiEffects effects;
        std::array<bool, 128> sounding {};             // notas de las tomas encendidas
        std::array<bool, 128> bent {};                 // teclas a las que una toma ha cambiado el tono
        std::array<bool, 128> controlsUsed {};         // controladores que ha movido alguna toma
        std::int64_t expectedPosition = -1;
        // Notas del teclado (pista armada) que han llegado al instrumento y aún no se han soltado:
        // su apagado pasa aunque la pista ya no esté armada, escuchando o grabando.
        std::array<bool, 128> liveHeld {};
        std::array<std::uint16_t, 128> liveHeldBy {};  // en qué teclado está pisada cada una
        int liveHeldCount = 0;
        bool liveSustain = false;
        bool wasHeard = true;                          // con equipo de fuera: la pista se oía en el bloque anterior
        void resetLive() noexcept { liveHeld.fill (false); liveHeldCount = 0; liveSustain = false; }
    };

    /** Qué se graba respecto al tramo marcado en la regla (el del bucle). */
    enum class RecordMode
    {
        normal = 0,     // desde el cursor hasta parar
        punch = 1,      // solo dentro del tramo: antes y después suena lo que había
        loopTakes = 2   // el tramo en bucle: cada vuelta es una toma
    };

    /** Los efectos MIDI de una pista, tal como se guardan en el proyecto (<MIDIFX>). */
    MidiEffectSettings readMidiEffects (const juce::XmlElement& xml);

    /** Punto con nombre en la regla (estrofa, estribillo...). */
    struct Marker
    {
        std::int64_t position = 0;
        juce::String name;
    };

    /** Controles de una pista que se cambian sin reconstruir nada (atómicos). */
    struct TrackControls
    {
        std::atomic<float> volume { 0.8f };   // 0..1,5 lineal
        std::atomic<float> pan { 0.0f };      // -1..1
        std::atomic<bool>  mute { false };
        std::atomic<bool>  solo { false };
        std::atomic<bool>  armed { false };
        std::atomic<bool>  monitor { true };  // escuchar la entrada cuando está armada
        std::atomic<float> peakLeft { 0.0f }, peakRight { 0.0f };
        std::atomic<float> inputPeak { 0.0f };   // lo que entra (lo que se graba), con la pista armada
        /** Alto de la pista en pantalla (0 = el normal). Se guarda en el proyecto, pero no se deshace: no es sonido. */
        std::atomic<int> viewHeight { 0 };
        std::atomic<bool> viewCollapsed { false };    // carpeta cerrada: no se ve lo de dentro
        std::atomic<bool> viewLanes { false };        // se ven sus carriles de tomas
        static constexpr int minViewHeight = 44, maxViewHeight = 320;

        /** Retardo de la salida para que llegue a la vez que lo que pasa por otros buses (lo crea rebuildArrangement). */
        std::unique_ptr<dsp::DelayLine> outputDelay;

        // Solo hilo de audio
        float gainLeft = 0.0f, gainRight = 0.0f;
        // Fundidos para que arrancar, parar, saltar o dar la vuelta al bucle no chasquee
        std::int64_t nextRead = -1;      // lo que tocaría leer si nada salta (-1: no se estaba leyendo)
        std::int64_t tailRead = 0;       // cola: lo que seguía sonando, mientras se apaga
        int tailLeft = 0;
        int fadeInDone = 1 << 30;        // muestras de fundido de entrada ya hechas
    };

    /** Máximo que se puede compensar entre dos caminos de la mezcla (muestras). */
    constexpr int maxPathDelay = 1 << 16;

    /** Mandos de un envío a un bus (atómicos). */
    struct SendControls
    {
        std::atomic<float> level { 0.5f };         // 0..1,5 lineal
        std::atomic<bool>  preFader { false };     // antes del volumen y el panorama de la pista

        /** Salida de más del instrumento que se manda (Send::output): lo que suena por ella en este trozo. Se reserva al crearlo. */
        std::unique_ptr<juce::AudioBuffer<float>> tap;

        // Solo hilo de audio
        float gainLeft = 0.0f, gainRight = 0.0f;
        dsp::DelayLine delay { maxPathDelay };
    };

    /** Copia de una pista que se manda a un bus, además de su salida. */
    struct Send
    {
        int busId = 0;                             // Track::id del bus
        /** 0: la señal de la pista. n: la salida de más n del plugin de instrumento (sin los pedales ni el volumen de la pista). */
        int output = 0;
        std::shared_ptr<SendControls> controls = std::make_shared<SendControls>();
    };

    /** Toma en una pista (muestras a la frecuencia del dispositivo): qué parte suena, fundidos y ganancia. */
    using TrackClip = PlacedClip;

    /** Una pasada alternativa de una pista: se guarda entera, y de ella se eligen los trozos que suenan. */
    struct TakeLane
    {
        int id = 0;                     // no se repite dentro de la pista
        juce::String name;
        std::vector<TrackClip> clips;   // sin pisarse
        std::vector<std::shared_ptr<const juce::XmlElement>> missing;   // tomas cuyo archivo no está (como Track::missingClips)
    };

    /** Pistas enlazadas: al mover una, se mueven las demás. */
    struct TrackGroup
    {
        int id = 0;
        juce::String name;
        bool linkMix = true;            // volumen (guardando la diferencia), silencio y solo
        bool linkEdit = true;           // seleccionar tomas y elegir carriles
    };

    /** Pedales de una toma. Van antes que los de la pista y siguen sonando (la cola) cuando la toma acaba. */
    struct ClipFx
    {
        std::shared_ptr<fx::EffectChain> chain = std::make_shared<fx::EffectChain>();

        // Solo hilo de audio
        juce::AudioBuffer<float> buffer { 2, 2048 };
        std::int64_t nextRead = -1;     // lo que tocaría leer si nada salta (-1: parados)
        int silent = 0;                 // muestras seguidas sin que salga nada
        int fadeInDone = 1 << 30;       // muestras de fundido de entrada ya hechas (al empezar a mitad de la toma)
        float last[2] {};               // lo último que ha salido
        float tail[2] {};               // al parar o saltar se va a cero desde ahí, para que no chasquee
        int tailLeft = 0;
    };

    /** Un aparato MIDI, como se guarda en la canción: en otro ordenador se busca por el nombre. */
    struct MidiDevice
    {
        juce::String identifier, name;
        bool isSet() const noexcept { return identifier.isNotEmpty() || name.isNotEmpty(); }
        bool operator== (const MidiDevice&) const = default;
    };

    /** Qué teclado toca en una pista MIDI. */
    struct MidiInputChoice
    {
        MidiDevice device;              // vacío: todos
        int channel = 0;                // 1..16; 0: todos
        bool operator== (const MidiInputChoice&) const = default;
    };

    /** Equipo de fuera (sintetizador, caja de ritmos...) al que manda sus notas una pista MIDI. */
    struct MidiOutputChoice
    {
        MidiDevice device;              // vacío: suena el instrumento de la pista
        int channel = 1;                // 1..16
        bool instrumentToo = false;     // además, el instrumento de la pista
        bool operator== (const MidiOutputChoice&) const = default;
    };

    struct Track
    {
        int id = 0;
        juce::String name;
        juce::Colour colour;
        TrackSource source = TrackSource::none;
        int inputChannel = 0;           // índice entre los canales de entrada activos
        bool stereoInput = false;       // usa inputChannel e inputChannel + 1
        std::shared_ptr<TrackControls> controls = std::make_shared<TrackControls>();
        std::shared_ptr<fx::EffectChain> chain = std::make_shared<fx::EffectChain>();
        std::vector<TrackClip> clips;   // en orden de grabación (las últimas tapan a las anteriores)
        std::shared_ptr<MidiInstrument> instrument;   // solo las pistas MIDI
        std::vector<std::shared_ptr<const juce::XmlElement>> missingClips;   // tomas cuyo archivo no está: se vuelven a guardar tal cual
        int outputBus = 0;                       // Track::id del bus por el que sale (0 = máster)
        std::vector<Send> sends;
        std::vector<AutomationLane> automation;
        MidiEffectSettings midiEffects;          // escala, acordes y arpegiador (pistas MIDI)
        MidiInputChoice midiInput;
        MidiOutputChoice midiOutput;
        bool followTempo = true;                 // sus tomas de audio se estiran al cambiar el tempo (si el proyecto lo hace)
        std::vector<TrackClip> frozenClips;      // congelada: suena este audio en vez de tomas, instrumento y pedales
        int folder = 0;                          // Track::id de la carpeta (o del bus) que la contiene (0: ninguna)
        int vca = 0;                             // Track::id del VCA al que sigue (0: ninguno)
        int group = 0;                           // TrackGroup::id (0: ninguno)
        std::vector<TakeLane> lanes;             // tomas alternativas

        bool isBus() const noexcept { return source == TrackSource::bus; }
        bool isFolder() const noexcept { return source == TrackSource::folder; }
        bool isVca() const noexcept { return source == TrackSource::vca; }
        /** Carpeta o VCA: por ella no pasa sonido, solo manda en otras. */
        bool isControl() const noexcept { return isFolder() || isVca(); }
        bool takesClips() const noexcept { return ! isBus() && ! isControl(); }
        /** fn (vector de tomas): las que suenan y las de cada carril. */
        template <typename Fn>
        void forEachClipList (Fn&& fn) { fn (clips); for (auto& l : lanes) fn (l.clips); }
        template <typename Fn>
        void forEachClipList (Fn&& fn) const { fn (clips); for (const auto& l : lanes) fn (l.clips); }
        bool mastered = false;                   // congelada con el resultado de masterizarla
        bool isFrozen() const noexcept { return ! frozenClips.empty(); }
        bool isMastered() const noexcept { return isFrozen() && mastered; }
        bool isMidi() const noexcept { return source == TrackSource::midi; }
    };

    /**
        Estudio multipista: pistas con tomas de audio, grabación desde las
        entradas o el instrumento, monitorización con efectos, metrónomo que
        se oye pero nunca se graba, proyecto en disco y exportación de la mezcla.

        Hilos:
        - Todo lo público (salvo process y prepare) se llama desde el hilo de interfaz.
        - process() desde el hilo de audio; no reserva memoria ni bloquea.
    */
    class StudioEngine final : public juce::ChangeBroadcaster
    {
    public:
        StudioEngine();
        ~StudioEngine() override;

        /** Carga asíncrona de plugins de efecto al abrir un proyecto. */
        using PluginLoader = std::function<void (const juce::String& identifier, double sampleRate, int blockSize,
                                                 std::function<void (std::unique_ptr<juce::AudioPluginInstance>, const juce::String&)>)>;
        void setPluginLoader (PluginLoader loader) { pluginLoader = std::move (loader); }

        /** Carga asíncrona de los instrumentos de la biblioteca de las pistas MIDI (al abrir un proyecto). */
        using InstrumentLoader = std::function<void (const InstrumentRef& ref, double sampleRate, int blockSize,
                                                     std::function<void (std::unique_ptr<instruments::Instrument>, const juce::String&)>)>;
        void setInstrumentLoader (InstrumentLoader loader);

        /** Pista cuyo instrumento no se ha podido cargar (no está en este ordenador, o falló). Suena con el incluido. */
        struct MissingInstrument
        {
            int trackId = 0;
            juce::String trackName;
            InstrumentRef ref;
        };
        std::vector<MissingInstrument> getMissingInstruments() const;
        /** Vuelve a cargar el instrumento de una pista (acaba de aparecer). No cambia el proyecto. */
        void retryInstrument (int trackId);

        // --- Dispositivo (llamado por AudioEngine) -------------------------------------------
        void prepare (double sampleRate, int blockSize, int inputLatency, int outputLatency);
        void deviceStopped();

        /** Tamaño máximo de bloque que acepta process(). */
        static constexpr int maxChunk = 2048;
        /** Fundido cruzado automático donde una toma tapa a otra (grabar encima, comping). */
        static constexpr double overlapCrossfadeSeconds = 0.010;
        /** Fundido para que arrancar, parar, saltar o dar la vuelta al bucle no chasquee. */
        static constexpr double declickSeconds = 0.005;

        /** Con automatización, la mezcla se calcula en trozos así de cortos para que los mandos sigan la curva. */
        static constexpr int automationChunk = 256;

        struct Transport
        {
            bool playing = false;
            std::int64_t position = 0;
            TempoMap::Span beats;          // pulsos de este trozo
            double beatEnd = 0.0;          // pulso con el que empezará el siguiente
            int beatsPerBar = 4;
            bool recordsDrums = false;     // se está grabando una pista cuya entrada es la caja de ritmos
        };

        /** Hilo de audio, al principio de cada trozo: aplica las órdenes pendientes y dice dónde está el transporte. */
        Transport beginBlock (int numSamples = maxChunk) noexcept;

        // Arrancar a la vez que otros (hilo de audio, antes de beginBlock)
        /** Se ha pedido reproducir y aún no ha empezado: el pulso y el compás de donde arrancaría. */
        struct PendingPlay { double beat = 0.0, bpm = 120.0; int beatsPerBar = 4; };
        std::optional<PendingPlay> pendingPlay() const noexcept;
        /** Mientras esté puesto, la orden de reproducir espera. */
        void holdPlay (bool hold) noexcept { playHeld = hold; }
        /** Hilo de interfaz: se ha pedido reproducir y está esperando. */
        bool isWaitingToPlay() const noexcept { return command.load() == static_cast<int> (Command::play); }

        /** Fuentes en directo de este trozo (pueden ser nullptr). */
        struct LiveSources
        {
            const float* instrumentLeft = nullptr;
            const float* instrumentRight = nullptr;
            const float* drumsLeft = nullptr;
            const float* drumsRight = nullptr;
            const float* systemLeft = nullptr;         // lo que suena en el ordenador, y con cuánto retraso llega
            const float* systemRight = nullptr;
            int systemLatency = 0;
            const juce::MidiBuffer* midi = nullptr;    // lo tocado en los teclados en este bloque
            int midiFrom = 0, midiTo = std::numeric_limits<int>::max();   // qué parte de 'midi' toca en este trozo
            const std::uint16_t* midiSources = nullptr;    // de qué teclado es cada mensaje de 'midi' (nullptr: no se sabe)
            int midiDelay = 0;                         // cuánto después de tocarlo llega (muestras)
            int blockOffset = 0;                       // dónde empieza este trozo en el bloque de la tarjeta
        };

        static constexpr int usedInstrument = 1;
        static constexpr int usedDrums = 2;

        /**
            Hilo de audio. Suma el estudio a las salidas (llamar después de beginBlock()).
            @returns máscara usedInstrument / usedDrums con las fuentes que ha usado alguna pista
                     armada (esas no deben sonar además directas).
        */
        int process (const float* const* inputs, int numInputs, const LiveSources& live,
                     float* const* outputs, int numOutputs, int numSamples) noexcept;

        double getSampleRate() const noexcept { return sampleRate.load(); }
        bool isDeviceRunning() const noexcept { return sampleRate.load() > 0.0 && running.load(); }

        // --- Proyecto ------------------------------------------------------------------------
        static juce::File defaultProjectsFolder();

        /** Crea un proyecto en una carpeta nueva, con las tres pistas de siempre (o sin ninguna). */
        juce::String newProject (const juce::File& folder, bool usualTracks = true);
        /** Crea un proyecto a partir de una plantilla (createTemplate). */
        juce::String newProject (const juce::File& folder, const juce::XmlElement& projectTemplate);
        /**
            El proyecto como plantilla: pistas con su entrada, instrumento, pedales, volumen, buses y envíos, el máster,
            el tempo y el compás. Sin tomas, marcadores, automatización ni cambios de tempo.
        */
        std::unique_ptr<juce::XmlElement> createTemplate() const;
        /**
            «Guardar como»: guarda el proyecto en 'folder' y sigue en él. El de antes se queda como se guardó la
            última vez. Los archivos tienen que estar ya copiados (studio::copyProjectFiles, en un hilo aparte).
        */
        juce::String continueIn (const juce::File& folder);
        /**
            Abre un proyecto. Si project.xml está dañado, abre la copia de seguridad más reciente que se
            pueda leer (y lo avisa en el texto devuelto, que entonces no es un error que impida trabajar).
        */
        juce::String openProject (const juce::File& folder);
        /** Guarda project.xml. Antes guarda el anterior en «Copias de seguridad» (las 10 últimas). */
        juce::String saveProject();

        // --- Autoguardado -----------------------------------------------------------------------
        /**
            Guarda los cambios sin guardar en project.autosave.xml (no toca project.xml). La interfaz lo
            llama cada pocos minutos; no hace nada si no hay cambios, si se graba o si se exporta.
        */
        juce::String autosave();
        /** Hay un autoguardado más nuevo que project.xml (el programa se cerró sin guardar). */
        bool hasAutosave() const;
        /** Abre el proyecto con lo del autoguardado (queda con cambios sin guardar). */
        juce::String restoreAutosave();
        /** Borra el autoguardado (se decidió no recuperarlo). */
        void discardAutosave();
        static constexpr int maxProjectBackups = 10;
        void closeProject();

        bool hasProject() const noexcept { return projectFolder != juce::File(); }
        juce::File getProjectFolder() const { return projectFolder; }
        juce::String getProjectName() const { return projectFolder.getFileName(); }
        bool isDirty() const noexcept { return dirty; }

        /**
            true si project.xml ha cambiado en disco desde que este motor lo abrió o lo guardó: otro
            programa (por ejemplo una IA con el servidor MCP de AudioMasterToolCLI) está editando el proyecto.
        */
        bool projectChangedOnDisk() const;
        /** Da por vistos los cambios del disco (el usuario prefiere seguir con lo suyo). */
        void acknowledgeDiskChange() { rememberProjectFile(); }

        /** El dispositivo cambió de frecuencia: hay que recargar las tomas. */
        bool needsSampleRateReload() const noexcept;
        juce::String reloadForSampleRate();

        // --- Tempo y metrónomo --------------------------------------------------------------
        /** Tempo y compás del principio de la canción (los cambios de dentro, si los hay, se quedan en su compás). */
        void   setTempo (double bpm);
        double getTempo() const noexcept { return tempoMap.getInitialBpm(); }
        void   setBeatsPerBar (int beats);
        int    getBeatsPerBar() const noexcept { return tempoMap.getInitialBeatsPerBar(); }

        /** Tempo y compás de toda la canción. */
        const TempoMap& getTempoMap() const noexcept { return tempoMap; }
        /**
            Cambia el mapa entero (se puede deshacer). Si las notas siguen al tempo, las tomas MIDI, los
            marcadores, el bucle y la automatización se quedan en su compás; las pistas con audio no se
            mueven ni se estiran. Devuelve por qué no se ha podido, o vacío.
        */
        juce::String setTempoMap (const TempoMap& map, const juce::String& undoDescription);

        /**
            Las tomas de audio también pueden seguir al tempo, estirándose sin cambiar de tono. Son tres pasos, porque
            estirar tarda: planTempoAudio (hilo de interfaz) dice qué hay que estirar, renderTempoAudio lo calcula (hilo
            de trabajo, sin tocar el proyecto) y setTempoMap con el plan lo pone todo a la vez (un paso de deshacer).
            Siempre se parte de la toma original: cambiar el tempo muchas veces no pierde calidad.
        */
        struct TempoAudioPlan
        {
            struct Render
            {
                std::shared_ptr<const ClipData> source;     // nullptr: se lee de sourceFile
                juce::File sourceFile;                      // la toma original
                double ratio = 1.0;                         // lo que dura respecto a la original
                std::shared_ptr<ClipData> result;           // con su archivo ya elegido; tras el cálculo, con el audio
            };
            struct Placement
            {
                int trackId = 0;
                size_t lane = 0;                            // 0: las que suenan; n: el carril n-1
                size_t clip = 0;
                TrackClip before, after;                    // after.clipId se pone al aplicarlo
                size_t render = 0;
            };
            std::vector<Render> renders;
            std::vector<Placement> placements;
            TempoMap map;
            double sampleRate = 0.0;
            bool isEmpty() const noexcept { return placements.empty(); }
        };
        juce::String planTempoAudio (const TempoMap& map, TempoAudioPlan& plan) const;
        static juce::String renderTempoAudio (TempoAudioPlan& plan, const std::function<bool (double)>& keepGoing);
        juce::String setTempoMap (const TempoMap& map, const juce::String& undoDescription, TempoAudioPlan plan);

        /** Qué hacer con el audio al cambiar el tempo (se guarda en el proyecto): preguntarlo la primera vez, estirarlo o dejarlo. */
        enum class AudioTempo { ask, follow, stay };
        void       setAudioTempo (AudioTempo a) noexcept { if (audioTempo != a) { audioTempo = a; dirty = true; } }
        AudioTempo getAudioTempo() const noexcept        { return audioTempo; }
        /** Una pista de audio que no se estira aunque las demás sí (una voz ya cantada a su tempo, un efecto...). */
        void setTrackFollowsTempo (int index, bool follows);
        /** Las notas MIDI siguen al tempo al cambiarlo (se guarda en el proyecto; los nuevos nacen con ello puesto). */
        void   setMidiFollowsTempo (bool f) noexcept { if (midiFollowsTempo != f) { midiFollowsTempo = f; dirty = true; } }
        bool   getMidiFollowsTempo() const noexcept  { return midiFollowsTempo; }
        /** Tomas en WAV de 32 bits en coma flotante en vez de 24 bits. */
        void   setRecordFloat (bool f) noexcept { recordFloat.store (f); }
        bool   isRecordFloat() const noexcept   { return recordFloat.load(); }
        /**
            Leer las tomas largas del disco según suenan, en vez de cargarlas enteras. Cambia las que se abran a partir de
            entonces (las del proyecto abierto, al volver a abrirlo). Es de este equipo, no del proyecto.
        */
        void   setStreamFromDisk (bool f) noexcept { streamFromDisk.store (f); }
        bool   streamsFromDisk() const noexcept    { return streamFromDisk.load(); }
        /** Veces que un trozo no ha llegado del disco a tiempo (ha sonado silencio). */
        int    getDiskMisses() const noexcept      { return disk.getMisses(); }
        /** Espera a que esté leído lo que viene ahora (para calcular más deprisa que el tiempo real: las pruebas). */
        bool   waitForDisk (int timeoutMs)         { return disk.prepare (position.load(), timeoutMs); }
        /** Memoria ocupada ahora por lo leído del disco. */
        std::int64_t getDiskBufferBytes() const noexcept { return disk.getBytes(); }
        /** Aviso si algo del disco ha fallado desde la última vez (vacío si no). */
        juce::String takeDiskWarning();
        /**
            Salidas por las que suena el metrónomo: 0 = 1-2 (con la mezcla), 1 = 3-4, 2 = 5-6, 3 = 7-8 (para
            mandarlo solo a los auriculares del batería o a un directo). Si el dispositivo no tiene esas
            salidas, suena por la 1-2.
        */
        void setClickOutputPair (int pair) noexcept { clickOutputPair.store (juce::jlimit (0, 3, pair)); }
        int  getClickOutputPair() const noexcept    { return clickOutputPair.load(); }
        /** Ley de panorama de las pistas (se guarda en el proyecto). */
        void   setPanLaw (PanLaw law) noexcept  { panLaw.store (static_cast<int> (law)); dirty = true; }
        PanLaw getPanLaw() const noexcept       { return static_cast<PanLaw> (panLaw.load()); }
        void   setClickEnabled (bool e) noexcept { clickEnabled.store (e); }
        bool   isClickEnabled() const noexcept   { return clickEnabled.load(); }
        void   setClickVolume (float v) noexcept { clickVolume.store (juce::jlimit (0.0f, 1.0f, v)); }
        float  getClickVolume() const noexcept   { return clickVolume.load(); }
        void   setCountInBars (int bars) noexcept { countInBars.store (juce::jlimit (0, 4, bars)); }
        int    getCountInBars() const noexcept    { return countInBars.load(); }
        void   setMasterVolume (float v) noexcept { masterVolume.store (juce::jlimit (0.0f, 1.5f, v)); }
        float  getMasterVolume() const noexcept   { return masterVolume.load(); }

        /** Ajuste manual de latencia de grabación (ms, se suma a la que informa el dispositivo). */
        void   setLatencyOffsetMs (double ms) noexcept { latencyOffsetMs.store (ms); }
        double getLatencyOffsetMs() const noexcept     { return latencyOffsetMs.load(); }
        int    getReportedLatency() const noexcept     { return inputLatency.load() + outputLatency.load(); }

        // --- Pistas ---------------------------------------------------------------------------
        int getNumTracks() const noexcept { return static_cast<int> (tracks.size()); }
        const Track& getTrack (int index) const { return tracks[static_cast<size_t> (index)]; }
        TrackControls& getControls (int index) { return *tracks[static_cast<size_t> (index)].controls; }
        fx::EffectChain& getChain (int index) { return *tracks[static_cast<size_t> (index)].chain; }

        static constexpr int maxTracks = TrackSet::capacity;
        int  addTrack (const juce::String& name, TrackSource source, int inputChannel, bool stereo);
        void removeTrack (int index);
        /**
            Una pista como preset: entrada, instrumento con sus mandos, pedales, volumen, panorama, color y a qué buses va
            (por su nombre). Sin tomas ni automatización.
        */
        std::unique_ptr<juce::XmlElement> createTrackPreset (int index) const;
        /** Pista nueva a partir de un preset. Devuelve su posición, o -1 y por qué. */
        int addTrackFromPreset (const juce::XmlElement& preset, juce::String& error);
        /** Pone el sonido de un preset en una pista que ya existe (sus tomas, su nombre y su entrada no cambian). */
        juce::String applyTrackPreset (int index, const juce::XmlElement& preset);
        void moveTrack (int from, int to);
        /** La pone justo antes o después de otra, en la misma carpeta que ella, con lo que lleve dentro. */
        bool placeTrack (int trackIndex, int besideIndex, bool after);
        /**
            Lleva un pedal a otra pista (o al máster, masterIndex): lo copia con sus mandos. En la misma, lo cambia de sitio.
            'at' es el hueco (-1: el último). La pista a la que siga un sidechain se quita si cerraría un círculo.
        */
        bool dropPedal (int fromTrack, int pedalUid, int toTrack, int at = -1);
        void setTrackName (int index, const juce::String& name);
        void setTrackSource (int index, TrackSource source, int inputChannel, bool stereo);
        void setTrackColour (int index, juce::Colour colour);
        // --- Pistas MIDI ----------------------------------------------------------------------
        /** Cambia el sonido de una pista MIDI (no se deshace). 'drumChannel' toca por el canal 10. */
        void setTrackInstrument (int index, std::unique_ptr<instruments::Instrument> instrument, const InstrumentRef& ref, bool drumChannel);
        instruments::Instrument* getTrackInstrument (int index) const;
        /** Toca por el canal 10 (batería General MIDI) o por el 1, sin cambiar de instrumento. */
        void setTrackInstrumentChannel (int index, bool drumChannel);
        /** Programa o preset del instrumento de una pista MIDI (SoundFont, plugins). */
        void setTrackInstrumentProgram (int index, int program);
        /** Batería de un SoundFont (programa del banco 128), en una pista que toca por el canal 10. */
        void setTrackDrumKit (int index, int program);
        InstrumentRef getTrackInstrumentRef (int index) const;
        bool isDrumTrack (int index) const;
        /** Hace sonar (velocidad > 0) o apaga una nota en una pista MIDI (piano roll, teclado en pantalla). */
        void playTrackNote (int index, int pitch, int velocity);

        /** Pista MIDI nueva con unas notas (p. ej. una progresión de acordes) desde 'position'. */
        juce::String addMidiSequence (const juce::String& trackName, const MidiSequence& sequence, std::int64_t position);
        /** Toma MIDI vacía (para escribir notas) en una pista MIDI. Devuelve su índice o -1. */
        int addMidiClip (int trackIndex, std::int64_t start, std::int64_t length);
        // --- Teclados y equipos MIDI -----------------------------------------------------------
        /** El número de un aparato (el de MidiEvent::source o el de MidiSink): 0 si ahora no está. */
        using MidiPortFinder = std::function<int (const MidiDevice& device, bool output)>;
        void setMidiPortFinder (MidiPortFinder finder);
        /** Adónde van las notas de las pistas con equipo de fuera y el reloj. Antes de que suene nada, y tiene que durar más que el estudio. */
        void setMidiSink (midi::MidiSink* sink) noexcept { midiSink = sink; }
        /** Se ha conectado o desconectado algún aparato (si ahora no se puede cambiar, se hace al llamar a updateMidiPorts). */
        void midiPortsChanged() { midiPortsStale = true; updateMidiPorts(); }
        void updateMidiPorts();
        void setTrackMidiInput (int index, const MidiInputChoice& choice);
        void setTrackMidiOutput (int index, const MidiOutputChoice& choice);
        /** Pistas que solo suenan en un equipo de fuera: en la exportación no están, a menos que se grabe su sonido en otra. */
        juce::StringArray getExternalOnlyTracks() const;

        /** Hay notas tocadas en los teclados que no se han grabado ni capturado. */
        bool canCaptureMidi() const noexcept { return midiCapture.hasNotes(); }
        /**
            Convierte en tomas lo último que se ha tocado en los teclados sin grabar. Con la canción sonando, en su sitio (y
            una toma por vuelta del bucle); parada, desde el cursor lo tocado después de la última pausa de más de
            capturePauseSeconds. Va a 'trackIndex' si es una pista MIDI y, si no, a una nueva (devuelve cuál).
        */
        juce::String captureMidi (int& trackIndex);
        static constexpr double capturePauseSeconds = 8.0;
        /** Importa un .mid a una pista MIDI (todas las pistas del archivo juntas). */
        juce::String importMidi (int trackIndex, const juce::File& file, std::int64_t position);
        /**
            Sustituye las notas de una toma MIDI en una pista (todas sus colocaciones). Las
            colocaciones que llegaban hasta el final de la toma se alargan si las notas pasan.
            Se puede deshacer. El .mid se escribe al guardar el proyecto.
        */
        /** ... 'show' (segundos de la toma): lo que tiene que quedar a la vista; si está recortada, se alarga hasta ahí.
            'onlyUid': solo esa colocación (TrackClip::uid); sus copias se quedan como estaban. */
        juce::String replaceClipMidi (int trackIndex, int clipId, const MidiSequence& sequence,
                                      const juce::String& undoDescription, int* newClipId = nullptr,
                                      std::optional<juce::Range<double>> show = std::nullopt, int onlyUid = 0);
        /** Guarda en un .mid lo que suena de una toma MIDI (su tramo, desde 0). */
        juce::String exportClipMidi (int trackIndex, int clipIndex, const juce::File& file) const;
        /** Las notas y los controladores que suenan de una toma MIDI colocada (su tramo, desde 0). */
        static MidiSequence soundingMidi (const ClipData& data, const TrackClip& placed);

        // --- Buses y envíos -------------------------------------------------------------------
        /** Un bus lleva pedales, volumen, panorama, salida y envíos como cualquier pista. Devuelve su posición o -1. */
        int addBus (const juce::String& name) { return addTrack (name, TrackSource::bus, 0, true); }

        // --- Carpetas, VCA y grupos ------------------------------------------------------------
        /** Carpeta con esas pistas dentro, en el sitio de la primera. Devuelve su posición o -1. */
        int  addFolder (const juce::String& name, const std::vector<int>& trackIndexes = {});
        /** Mete la pista en una carpeta (o en un bus, y entonces sale por él); 0 la saca. false si no se puede. */
        bool setTrackFolder (int trackIndex, int folderId);
        bool canSetTrackFolder (int trackIndex, int folderId) const;
        /** Cuántas carpetas la contienen. */
        int  folderDepth (int trackIndex) const;
        /** Está dentro de una carpeta cerrada. */
        bool isInClosedFolder (int trackIndex) const;
        /** Tiene pistas dentro. */
        bool isParent (int trackIndex) const;
        /** La pista y todo lo que lleva dentro: siempre van seguidas. Devuelve la posición que sigue a la última. */
        int  endOfFolder (int trackIndex) const;

        /** VCA nuevo que manda en esas pistas. Devuelve su posición o -1. */
        int  addVca (const juce::String& name, const std::vector<int>& trackIndexes = {});
        bool setTrackVca (int trackIndex, int vcaId);
        bool canSetTrackVca (int trackIndex, int vcaId) const;
        /** Lo que suman a esa pista las carpetas y los VCA que mandan en ella (lineal; 0 si alguno la silencia). */
        float getControlGain (int trackIndex) const;

        const std::vector<TrackGroup>& getGroups() const noexcept { return trackGroups; }
        const TrackGroup* findGroup (int groupId) const noexcept;
        /** Enlaza esas pistas (dejan el grupo que tuvieran). Devuelve el identificador o 0. */
        int  createGroup (const juce::String& name, const std::vector<int>& trackIndexes);
        void setTrackGroup (int trackIndex, int groupId);
        void setGroup (const TrackGroup& edited);
        void removeGroup (int groupId);
        /** Con false, los grupos no hacen nada hasta volver a encenderlos (no se guarda). */
        void setGroupsActive (bool active) noexcept { groupsActive = active; }
        bool areGroupsActive() const noexcept       { return groupsActive; }
        /** Las pistas que se editan con esa, ella incluida. */
        std::vector<int> editGroupOf (int trackIndex) const;
        /** Solo, también en las de su grupo. */
        void setSolo (int trackIndex, bool solo);
        /** true si mandar esa pista a ese bus cerraría un círculo (el bus ya depende de ella). */
        bool routeWouldLoop (int trackIndex, int busId) const;
        /** Por dónde sale la pista: el identificador de un bus, o 0 para el máster. false si no se puede. */
        bool setTrackOutput (int trackIndex, int busId);
        /** Añade un envío (o devuelve el que ya hay). -1 si no se puede. */
        int  addSend (int trackIndex, int busId);
        void removeSend (int trackIndex, int busId);
        void setSendPreFader (int trackIndex, int busId, bool preFader);
        /** El envío de la pista a ese bus (los de las salidas del instrumento no cuentan). */
        const Send* findSend (int trackIndex, int busId) const;

        // --- Salidas separadas de un instrumento ------------------------------------------------
        /** Salidas de más del plugin de una pista MIDI (batería por piezas, varios sonidos a la vez...). Vacío si solo tiene una. */
        juce::StringArray getInstrumentOutputs (int trackIndex) const;
        /** Bus (Track::id) al que va esa salida, de 1 en adelante, o 0. */
        int  getInstrumentOutputBus (int trackIndex, int output) const;
        /** Lleva esas salidas a buses nuevos, debajo de la pista: cada una con sus pedales y su volumen. Un paso de deshacer. */
        juce::String separateInstrumentOutputs (int trackIndex, const std::vector<int>& outputs);
        bool usesInstrumentOutputs (int trackIndex) const;
        static Send makeOutputSend (int busId, int output);
        static constexpr int maxInstrumentOutputs = 64;
        static constexpr int maxSends = 8;

        // --- Mandos y automatización ----------------------------------------------------------
        /** En vez de una pista, el máster (volumen general y sus pedales). */
        static constexpr int masterIndex = -1;

        struct AutomationInfo
        {
            AutomationId id;
            juce::String name;          // «Volumen», «Envío a Reverb», «Reverb · Mezcla»
            float min = 0.0f, max = 1.0f;
            AutomationShape shape = AutomationShape::linear;
            juce::String unit;          // "dB", "Hz"... Volumen y envíos: "gain" (lineal, se enseña en dB)
            juce::StringArray choices;  // listas: el valor es la posición
            bool fixed = false;         // se mueve a mano, pero no admite curva (cambiarlo recalcula el efecto)
        };
        /** Un valor escrito como lo lee una persona: «-3,5 dB», «2,50 kHz», «Izq. 30 %». */
        static juce::String formatAutomation (const AutomationInfo& info, float value);
        // --- Efectos MIDI -------------------------------------------------------------------
        /** Escala, acordes y arpegiador entre las notas de la pista y su instrumento. Los cambios seguidos se deshacen de una vez. */
        void setMidiEffects (int trackIndex, MidiEffectSettings settings);
        /** Escribe en las tomas de la pista las notas tal como suenan con los efectos, y los apaga. Vacío, o el error. */
        juce::String writeMidiEffects (int trackIndex);

        /** Todo lo que se puede automatizar en una pista (o en el máster), tal como está ahora. */
        std::vector<AutomationInfo> getAutomatable (int trackIndex) const;
        std::optional<AutomationInfo> describeAutomation (int trackIndex, const AutomationId& id) const;

        const std::vector<AutomationLane>& getAutomation (int trackIndex) const;
        const AutomationLane* findAutomation (int trackIndex, const AutomationId& id) const;
        /** La curva mueve ese mando ahora (existe y está encendida). */
        bool isAutomated (int trackIndex, const AutomationId& id) const;
        /** Sustituye los puntos de una curva (vacío = la quita). Se puede deshacer. */
        bool setAutomationPoints (int trackIndex, const AutomationId& id, std::vector<AutomationPoint> points, const juce::String& undoDescription);
        void setAutomationEnabled (int trackIndex, const AutomationId& id, bool enabled);

        /** Escribir: mover un mando deja su recorrido (sonando) o un punto en el cursor (parado). */
        void setAutomationWrite (bool w);
        bool isAutomationWrite() const noexcept { return automationWrite; }

        float getControlValue (int trackIndex, const AutomationId& id) const;
        /**
            El usuario ha movido un mando: lo cambia y, según el caso, guarda un paso de deshacer (uno por
            gesto) o escribe automatización. Con la curva encendida y sin «Escribir» no hace nada: manda la curva.
        */
        void moveControl (int trackIndex, const AutomationId& id, float value, const juce::String& undoKey = {});
        /** Principio y final de un arrastre: mientras dura, la curva no mueve ese mando. */
        void beginControlGesture (int trackIndex, const AutomationId& id);
        void endControlGesture (int trackIndex, const AutomationId& id);

        /**
            Guarda cómo está la mezcla (volúmenes, envíos, pedales y sus mandos) antes de cambiar algo que no
            pasa por moveControl(). Cambios seguidos con la misma clave son un solo paso de deshacer.
        */
        void beginMixerChange (const juce::String& key, const juce::String& description);
        /** Se han añadido, quitado o movido pedales de esa cadena (o la del máster): ajusta sus curvas. */
        void chainStructureChanged (int trackIndex);

        // --- Congelar -------------------------------------------------------------------------
        /**
            Congelar: la pista suena ya calculada (instrumento, pedales y su automatización) y deja de gastar
            procesador. Volumen, panorama, silencio y envíos siguen vivos; las tomas y los pedales no se tocan
            hasta descongelarla. renderFrozen() bloquea (hilo de trabajo; el estudio calla mientras dura);
            applyFrozen() coloca el resultado (hilo de interfaz) y se puede deshacer.
        */
        juce::String canFreeze (int trackIndex) const;
        struct FrozenRender
        {
            int trackId = 0;
            std::shared_ptr<ClipData> clip;
            bool mastered = false;
        };
        juce::String renderFrozen (int trackIndex, const std::function<bool (double progress)>& keepGoing, FrozenRender& result);
        juce::String applyFrozen (const FrozenRender& render);
        /**
            La pista pasa a sonar con este audio, ya masterizado a partir de lo que dio renderFrozen(). Es una pista
            congelada: sus tomas y pedales siguen ahí, y descongelar la deja como estaba. Se puede deshacer.
        */
        juce::String applyMastered (int trackId, const juce::AudioBuffer<float>& audio, double gainDb);
        bool unfreeze (int trackIndex);
        /** Por qué no se pueden cambiar las tomas de esa pista (es un bus, está congelada), o vacío. */
        juce::String clipsLocked (int trackIndex) const;

        /**
            Sustituye la cadena de efectos de una pista por la de un preset (los plugins se cargan aparte).
            Las curvas de los pedales que siguen en la cadena nueva (el mismo pedal; si hay varios iguales,
            por su orden) se conservan; las de los que ya no están se borran y se devuelven sus nombres.
        */
        juce::StringArray loadChainPreset (int trackIndex, const juce::XmlElement& chainXml);

        // --- Sidechain ------------------------------------------------------------------------
        // Un pedal con sidechain sigue a otra pista por su Track::id (ChainSlot::setKeyTrack). La señal
        // se toma después de los pedales de esa pista y antes de su volumen: silenciada también manda.
        /** Posición de la pista con ese identificador, o -1. */
        int trackIndexForId (int trackId) const noexcept;
        /** true si seguir a 'sourceTrackId' desde esa pista cerraría un círculo (la otra ya depende de ella). */
        bool sidechainWouldLoop (int trackIndex, int sourceTrackId) const;

        /** Marca el proyecto como modificado (p. ej. tras tocar un control atómico). */
        void markDirty() noexcept { dirty = true; }

        // --- Tomas ----------------------------------------------------------------------------
        std::shared_ptr<const ClipData> getClip (int clipId) const;
        void moveClip (int trackIndex, int clipIndex, std::int64_t newStart);
        void deleteClip (int trackIndex, int clipIndex);

        /** Divide la toma en 'at' (posición del proyecto). */
        bool splitClip (int trackIndex, int clipIndex, std::int64_t at);
        /** Recorte, fundidos y ganancia de una toma (se valida contra el audio que tiene). */
        void setClipEdit (int trackIndex, int clipIndex, const TrackClip& edited, const juce::String& undoDescription);
        /** Comping: en el tramo [from, to) suena esta toma (se pone por encima de las demás). */
        bool useTakeForRange (int trackIndex, int clipIndex, std::int64_t from, std::int64_t to);
        /** Muestras grabadas de una toma (lo máximo que se puede alargar). */
        std::int64_t getClipSourceLength (int clipId) const;

        /**
            Sustituye el audio de una toma en una pista (todas sus colocaciones) por otro del mismo
            largo, p. ej. afinado a mano. Se guarda como WAV nuevo en la carpeta Audio (el original
            no se toca) y se puede deshacer.
        */
        juce::String replaceClipAudio (int trackIndex, int clipId, const juce::AudioBuffer<float>& audio,
                                       const juce::String& nameSuffix, const juce::String& undoDescription,
                                       int* newClipId = nullptr, juce::File* newFile = nullptr);

        // --- Edición por tramos y portapapeles ---------------------------------------------------
        /** Lo copiado: un tramo de una o varias pistas (los trozos empiezan en 0). */
        struct Clipboard
        {
            std::int64_t length = 0;
            std::vector<std::vector<TrackClip>> tracks;
            bool loose = false;         // tomas sueltas: al pegarlas no se borra lo que haya entre ellas
            bool isEmpty() const noexcept { return tracks.empty() || length <= 0; }
        };
        /** Lo que suena en [from, to) de las pistas firstTrack..lastTrack. */
        Clipboard copyRange (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to) const;
        /** Una toma sola, tal cual (con sus fundidos y su volumen). */
        Clipboard copyClip (int trackIndex, int clipIndex) const;
        /** Borra el audio de [from, to) en esas pistas (queda silencio). */
        bool eraseRange (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to, const juce::String& undoDescription);
        /** Pega en 'at' a partir de la pista firstTrack, sustituyendo lo que haya; crea pistas si faltan. */
        bool paste (const Clipboard& clipboard, int firstTrack, std::int64_t at, const juce::String& undoDescription);
        /** Quita el tiempo [from, to) de todas las pistas (lo de después se adelanta). */
        bool removeTime (std::int64_t from, std::int64_t to);
        /** Inserta silencio en todas las pistas (lo de después se retrasa). */
        bool insertTime (std::int64_t at, std::int64_t length);
        // --- Edición ripple --------------------------------------------------------------------------
        /** Qué se mueve con lo que se quita, se pega, se mueve o se recorta. */
        enum class Ripple
        {
            off = 0,
            track = 1,      // lo de después en las mismas pistas
            all = 2         // lo de después en todas las pistas, y los marcadores
        };
        /** Borra [from, to) en esas pistas y cierra el hueco (con 'all', quita ese tiempo de la canción). */
        bool rippleErase (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to, Ripple ripple, const juce::String& undoDescription);
        /** Pega haciendo sitio antes. */
        bool ripplePaste (const Clipboard& clipboard, int firstTrack, std::int64_t at, Ripple ripple, const juce::String& undoDescription);
        /** Como setClipEdit para un recorte: el principio se queda donde estaba y lo de después se acerca o se aleja. */
        void rippleTrim (int trackIndex, int clipIndex, const TrackClip& edited, Ripple ripple, const juce::String& undoDescription);

        // --- Varias tomas a la vez (por TrackClip::uid) -------------------------------------------------
        struct ClipRef { int track = -1, clip = -1; };
        /** Dónde está esa toma ahora ({-1, -1} si ya no está). */
        ClipRef findClip (int uid) const noexcept;
        /** Esas tomas y las de sus grupos. */
        std::vector<int> withGroups (const std::vector<int>& uids) const;
        /** Las mueve juntas, 'trackDelta' pistas más abajo. false si alguna no cabe ahí (no se mueve ninguna). */
        bool moveClips (const std::vector<int>& uids, std::int64_t delta, int trackDelta, Ripple ripple = Ripple::off);
        bool canMoveClips (const std::vector<int>& uids, int trackDelta) const;
        bool deleteClips (const std::vector<int>& uids, Ripple ripple = Ripple::off, const juce::String& undoDescription = {});
        /** Divide las que pasan por 'at'. Devuelve cuántas. */
        int  splitClips (const std::vector<int>& uids, std::int64_t at);
        Clipboard copyClips (const std::vector<int>& uids) const;
        /** Suma decibelios al volumen de cada una. */
        bool changeClipsGain (const std::vector<int>& uids, float deltaDb);
        /** Las agrupa (dejan el grupo que tuvieran). */
        bool groupClips (const std::vector<int>& uids);
        bool ungroupClips (const std::vector<int>& uids);

        // --- Carriles de tomas ---------------------------------------------------------------------------
        /** Reparte lo que hay en la pista en carriles. Lo que suena no cambia. */
        bool createTakeLanes (int trackIndex);
        /** En [from, to) suena lo de ese carril; en las pistas de un grupo con la edición enlazada, el mismo de cada una. */
        bool useTakeLane (int trackIndex, int laneId, std::int64_t from, std::int64_t to);
        /** Se oye ese carril entero en vez de lo elegido, para compararlo (0: lo elegido). No se guarda. */
        void auditionTakeLane (int trackIndex, int laneId);
        int  getAuditionedLane (int trackIndex) const;
        /** Guarda como carril lo que suena ahora. */
        bool keepAsTakeLane (int trackIndex);
        bool removeTakeLane (int trackIndex, int laneId);
        /** Quita todos: queda lo que suena. */
        bool removeTakeLanes (int trackIndex);
        void renameTakeLane (int trackIndex, int laneId, const juce::String& name);

        // --- Pedales de una toma ---------------------------------------------------------------------------
        /** La cadena de esa toma, o nullptr si no tiene. */
        fx::EffectChain* getClipChain (int trackIndex, int clipIndex) const;
        /** La misma, para quien la enseña: sigue viva aunque la toma desaparezca. */
        std::shared_ptr<fx::EffectChain> shareClipChain (int trackIndex, int clipIndex) const;
        /** Le pone una cadena vacía si no tenía. nullptr si no puede llevarla (MIDI, congelada). */
        fx::EffectChain* createClipChain (int trackIndex, int clipIndex);
        bool removeClipChain (int trackIndex, int clipIndex);
        /** Sustituye los pedales de la toma por los de un preset. */
        void loadClipChainPreset (int trackIndex, int clipIndex, const juce::XmlElement& chainXml);
        /** Los trozos de una toma partida comparten los pedales: esta se queda con una copia suya. */
        bool separateClipChain (int trackIndex, int clipIndex);
        bool sharesClipChain (int trackIndex, int clipIndex) const;
        /** Después de poner, quitar u ordenar pedales de una toma. */
        void clipChainChanged();

        /** true si alguna pista armada graba lo que suena en el ordenador. */
        bool wantsSystemAudio() const;

        /** Mueve una toma a otra pista (y posición). */
        bool moveClipToTrack (int trackIndex, int clipIndex, int newTrack, std::int64_t newStart);
        /** Volumen de la toma para que su pico quede en targetDb (de -24 a +12 dB de ganancia). */
        bool normalizeClip (int trackIndex, int clipIndex, float targetDb = -1.0f);
        /** Los tramos que suenan de una toma de audio, contados desde donde empieza (para enseñarlos antes de cortar). */
        static std::vector<SampleRange> findSounds (const ClipData& data, const TrackClip& clip, const StripSettings& settings);
        /**
            Quita los silencios de una toma de audio: queda troceada, con cada trozo en su sitio. Lo que hubiera debajo en esos
            huecos también se quita. Devuelve cuántos trozos quedan (0: no se ha cambiado nada).
        */
        int stripSilence (int trackIndex, int clipIndex, const StripSettings& settings);
        /** Da la vuelta al audio de la toma (WAV nuevo; las otras colocaciones no cambian). */
        juce::String reverseClip (int trackIndex, int clipIndex);

        /** Portapapeles del proyecto (se vacía al abrir o cerrar otro). */
        void setClipboard (Clipboard c) { clipboard = std::move (c); }
        const Clipboard& getClipboard() const noexcept { return clipboard; }
        /** Fundido corto de los cortes (2 ms). */
        std::int64_t edgeFadeSamples() const noexcept;

        /**
            Pone otro audio (del largo que sea) en una colocación concreta, con el recorte y los fundidos de
            'placement'. WAV nuevo en la carpeta Audio; se puede deshacer. No guarda el proyecto.
        */
        juce::String setClipAudio (int trackIndex, int clipIndex, juce::AudioBuffer<float> audio, const TrackClip& placement,
                                   const juce::String& nameSuffix, const juce::String& undoDescription);

        /** Audio de un archivo del proyecto (el ya cargado si alguna toma lo usa). */
        std::shared_ptr<const ClipData> loadProjectAudio (const juce::File& file, juce::String& error);

        // --- Deshacer ---------------------------------------------------------------------------
        // Cubre pistas, tomas, marcadores, tempo, automatización y la mezcla: volúmenes, panoramas, silencios,
        // envíos y los pedales con sus mandos. No los mandos que se tocan en la ventana de un plugin.
        bool canUndo() const noexcept { return ! undoStack.empty() && ! structureLocked(); }
        bool canRedo() const noexcept { return ! redoStack.empty() && ! structureLocked(); }
        /** Lo que haga 'edits' queda en un solo paso de deshacer (el primero, que es como estaba todo antes). */
        void asOneUndo (const std::function<void()>& edits);
        juce::String getUndoDescription() const { return undoStack.empty() ? juce::String() : undoStack.back().description; }
        juce::String getRedoDescription() const { return redoStack.empty() ? juce::String() : redoStack.back().description; }
        bool undo();
        bool redo();
        static constexpr size_t maxUndoSteps = 100;

        // --- Marcadores ---------------------------------------------------------------------------
        /** Ordenados por posición. Se guardan en el proyecto y siguen a «quitar tiempo» e «insertar silencio». */
        const std::vector<Marker>& getMarkers() const noexcept { return markers; }
        /** Añade uno (si ya hay otro a menos de 10 ms, lo renombra). Sin nombre, se numera. Se puede hacer grabando. */
        void addMarker (std::int64_t at, const juce::String& name = {});
        void renameMarker (int index, const juce::String& name);
        void removeMarker (int index);
        /** Posición del marcador siguiente (o anterior) a 'from'; -1 si no hay. */
        std::int64_t markerAfter (std::int64_t from) const noexcept;
        std::int64_t markerBefore (std::int64_t from) const noexcept;
        static constexpr int maxMarkers = 500;

        // --- Escucha (solo lo que sale por los altavoces: ni grabación, ni medidores, ni exportación) ---
        void setMonitorMono (bool b) noexcept { monitorMono.store (b); }
        bool isMonitorMono() const noexcept   { return monitorMono.load(); }
        /** Baja la escucha 20 dB (para hablar o descansar) sin tocar el volumen de la mezcla. */
        void setMonitorDim (bool b) noexcept  { monitorDim.store (b); }
        bool isMonitorDim() const noexcept    { return monitorDim.load(); }
        /** Correlación de fase de la mezcla: 1 = mono, 0 = muy abierta, < 0 = se cancela al pasarla a mono. */
        float getCorrelation() const noexcept { return correlation.load(); }

        // --- Bucle -------------------------------------------------------------------------------
        /** Región de bucle (muestras). Al reproducir (no al grabar) vuelve a 'start' al llegar a 'end'. */
        void setLoopRange (std::int64_t start, std::int64_t end);
        void setLoopEnabled (bool enabled);
        bool isLoopEnabled() const noexcept { return loopEnabled.load(); }
        std::int64_t getLoopStart() const noexcept { return loopStart.load(); }
        std::int64_t getLoopEnd() const noexcept { return loopEnd.load(); }

        /** Importa un archivo de audio a una pista (se copia como WAV dentro del proyecto). */
        juce::String importAudio (int trackIndex, const juce::File& file, std::int64_t position);
        /**
            Lo mismo en tres pasos, para que un archivo largo no pare la interfaz: startAudioImport() y finishAudioImport()
            en el hilo de interfaz; entre los dos, convertAudioImport() en cualquier otro.
        */
        struct AudioImport
        {
            juce::File source, destination;
            double sampleRate = 0.0;
            bool floatingPoint = true, fromDisk = true;
            std::shared_ptr<ClipData> clip;
        };
        juce::String startAudioImport (int trackIndex, const juce::File& file, AudioImport& incoming) const;
        static juce::String convertAudioImport (AudioImport& incoming, const std::function<bool (double)>& keepGoing);
        /** Si no se puede poner, borra el archivo que se había creado. */
        juce::String finishAudioImport (int trackIndex, const AudioImport& incoming, std::int64_t position);

        /**
            Añade audio ya generado (p. ej. la caja de ritmos) como toma en una pista nueva,
            empezando en 'position'. Se guarda como WAV dentro del proyecto.
        */
        juce::String addRenderedClip (const juce::String& trackName, const juce::AudioBuffer<float>& audio, std::int64_t position);
        /**
            Lo mismo en una pista de audio que ya existe (o en una nueva con 'trackIndex' = -1, que vuelve con su
            número). En el mismo paso de deshacer quita las tomas 'replacedClips' (la nueva hereda el volumen de la
            primera). Queda por debajo de las que empiezan más tarde: así una frase no tapa el principio de la siguiente.
        */
        juce::String placeRenderedClip (int& trackIndex, const juce::String& name, const juce::AudioBuffer<float>& audio, std::int64_t position,
                                        const std::vector<int>& replacedClips, juce::File* newFile = nullptr);

        /**
            Varias versiones del mismo trozo encima de lo que haya en una pista de audio: suena la primera y las demás
            quedan debajo de ella, como al grabar en bucle. Un solo paso de deshacer; guarda el proyecto.
        */
        juce::String layTakes (int trackIndex, const juce::String& name, const juce::String& undoDescription,
                               const std::vector<juce::AudioBuffer<float>>& takes, std::int64_t position, std::vector<juce::File>& files);

        /** Final de la última toma (muestras). */
        std::int64_t getProjectLength() const;

        // --- Transporte -----------------------------------------------------------------------
        void play();
        juce::String record();
        /** Cómo graba record(). Los modos punch y loopTakes usan el tramo de setLoopRange(). Se guarda en el proyecto. */
        void setRecordMode (RecordMode mode) noexcept;
        RecordMode getRecordMode() const noexcept { return recordMode; }
        /** Para. Si se grababa, las tomas se cierran y se cargan en segundo plano (ver completeRecording). */
        void stop();
        void locate (std::int64_t position);
        bool isPlaying() const noexcept   { return playing.load(); }
        /** Grabando, o cerrando las tomas de la última grabación (mientras tanto no se edita). */
        bool isRecording() const noexcept { return recordSession.get() != nullptr || pendingTakes != nullptr; }

        /**
            Coloca en sus pistas las tomas de la última grabación cuando terminan de cargarse en
            segundo plano (hilo de interfaz). Con 'wait' espera a que terminen. Devuelve true si
            ha colocado algo (o descartado una grabación vacía).
        */
        bool completeRecording (bool wait);

        /**
            true (una vez) si el dispositivo de audio se paró en mitad de una grabación (interfaz
            desconectada o cambio de ajustes). La interfaz debe llamar a stop() para cerrar las tomas.
        */
        bool takeRecordingInterrupted() noexcept;

        /**
            Busca tomas de una grabación que se cortó (el programa se cerró grabando), repara su
            cabecera y las coloca en su pista. Se llama al abrir un proyecto; devuelve cuántas.
        */
        int recoverInterruptedTakes();
        bool isExporting() const noexcept { return exporting.load(); }
        std::int64_t getPosition() const noexcept  { return position.load(); }
        std::int64_t getPlayStart() const noexcept { return playStart.load(); }

        /** Mensajes de la última grabación (desbordamientos, tomas descartadas...). */
        juce::StringArray takeWarnings();
        /** Añade un aviso para la interfaz (sale con los de la grabación). */
        void addWarning (const juce::String& text) { warnings.add (text); }

        float consumeMasterPeak (int channel) noexcept;
        /** Lo último que ha salido del máster (después de sus pedales y del volumen; sin MONO, DIM ni metrónomo). */
        const dsp::StereoTap& getMasterTap() const noexcept { return masterTap; }

        // --- Máster ---------------------------------------------------------------------------
        /** Pedalera de la mezcla (después de todas las pistas y antes del volumen general). */
        fx::EffectChain& getMasterChain() const noexcept { return *masterChain; }
        juce::StringArray loadMasterPreset (const juce::XmlElement& chainXml);

        /** Medidas de sonoridad de la salida del estudio (se reinician al empezar a reproducir). */
        struct LoudnessReading
        {
            double momentary = dsp::LoudnessMeter::silence;
            double shortTerm = dsp::LoudnessMeter::silence;
            double integrated = dsp::LoudnessMeter::silence;
            double truePeak = dsp::LoudnessMeter::silence;
        };
        LoudnessReading getLoudness() const noexcept;

        // --- Exportación ----------------------------------------------------------------------
        /**
            Solo un trozo de la canción (muestras). Se empieza a calcular bastante antes y se tira lo de antes, para que
            reverbs, ecos, compresores y notas largas lleguen como en la canción entera. Vacío: todo.
        */
        struct RenderRange
        {
            // Con constructores: es un argumento por defecto dentro de la propia clase
            RenderRange() noexcept : from (0), to (0) {}
            RenderRange (std::int64_t f, std::int64_t t) noexcept : from (f), to (t) {}
            std::int64_t from, to;
            bool active() const noexcept { return to > from; }
        };
        struct ExportOptions
        {
            bool normalize = false;        // ajustar el volumen a una sonoridad
            double targetLufs = -14.0;     // Spotify / YouTube -14, Apple Music -16, EBU R128 -23
            double ceilingDb = -1.0;       // techo del limitador final
            int bitDepth = 24;             // 16 (con tramado TPDF), 24 o 32 (coma flotante)
            double outputRate = 0.0;       // frecuencia del archivo (0: la del proyecto)
            RenderRange range;             // solo ese tramo, sin la cola de después
        };

        struct ExportReport
        {
            double integratedBefore = dsp::LoudnessMeter::silence;   // sonoridad de la mezcla tal cual
            double integrated = dsp::LoudnessMeter::silence;         // la del archivo
            double truePeak = dsp::LoudnessMeter::silence;           // pico real del archivo (dBTP)
            double appliedGainDb = 0.0;
            double limiterMaxDb = 0.0;                               // reducción máxima del limitador (al ajustar el volumen)
            juce::StringArray warnings;                              // avisos del ajuste de volumen (no llega, aplasta...)
        };

        /**
            Mezcla todo el proyecto (sin metrónomo) en un WAV de 24 bits. Bloquea:
            llamar desde un hilo de trabajo. Mientras dura, el estudio deja de sonar.
            Con 'normalize' mezcla en memoria y le aplica el volumen y el limitador de pico real del
            masterizador (sin tocar el sonido) hasta llegar a la sonoridad pedida sin pasar del techo.
        */
        juce::String exportMix (const juce::File& wavFile,
                                const std::function<bool (double progress)>& keepGoing,
                                const ExportOptions& options, ExportReport* report);
        juce::String exportMix (const juce::File& wavFile, const std::function<bool (double progress)>& keepGoing)
        {
            return exportMix (wavFile, keepGoing, ExportOptions(), nullptr);
        }

        /** Pistas que van juntas en un archivo (posiciones, desde 0). */
        struct StemGroup
        {
            juce::String name;
            std::vector<int> tracks;
        };

        /** Recibe el audio de cada pista (por su posición) según se calcula. Devuelve false para parar. */
        using TrackSink = std::function<bool (int track, const float* left, const float* right, int numSamples)>;
        /**
            Calcula lo que cada pista (y cada bus) aporta a la mezcla, con sus pedales, volumen y panorama, sin
            escribir nada en el disco: para medir. Los silencios y los solos se respetan. Bloquea.
        */
        juce::String renderTracks (const RenderRange& range, const TrackSink& sink, const std::function<bool (double progress)>& keepGoing);

        /**
            Exporta cada pista que suena (no silenciada y con tomas) a su propio WAV de 32 bits en coma
            flotante dentro de 'folder': «01 - Nombre.wav»... Todas empiezan en el 0 del proyecto y
            duran lo mismo, así se colocan alineadas en cualquier programa. Cada pista va con sus
            pedales, volumen y panorama; con 'throughMaster' también pasa por la cadena del máster y el
            volumen general (si no, quedan para mezclarlas o masterizarlas fuera). Los solos se ignoran.
            Bloquea (hilo de trabajo). 'files' recibe los archivos escritos.

            Lo que va por un bus sale en el archivo del bus. Con 'groups', en cambio, hay un archivo por grupo
            con lo que se oiría dejando esas pistas en solo: pasan por sus buses y sus envíos.
        */
        juce::String exportStems (const juce::File& folder, const std::function<bool (double progress)>& keepGoing,
                                  bool throughMaster, juce::Array<juce::File>* files = nullptr,
                                  const std::vector<StemGroup>& groups = {}, const RenderRange& range = {});

        /** Hilos para calcular pistas a la vez al exportar (0: los que tenga el equipo; 1: de una en una). */
        void setRenderThreads (int n) noexcept { renderThreads = std::max (0, n); }

        /**
            Abre un proyecto a partir del texto de su project.xml, para calcularlo aparte mientras el original
            se sigue editando. No escribe nada en su carpeta mientras no se llame a saveProject().
        */
        juce::String openSnapshot (const juce::File& folder, const juce::String& projectXml);

        juce::AudioFormatManager& getFormatManager() noexcept { return formats; }

    private:
        struct RtSegment
        {
            std::int64_t start, length, offset;
            const ClipData* clip;
            PlacedClip placed;      // la toma a la que pertenece (fundidos y ganancia)
            float gain;             // ganancia lineal de la toma
            std::int64_t xfadeIn = 0, xfadeOut = 0;   // fundidos cruzados donde una toma tapa a otra
            ClipFx* fx = nullptr;                     // pedales de la toma: no va directa a la pista
        };
        /** Los trozos de una pista que pasan por los mismos pedales de toma. */
        struct RtClipFx
        {
            ClipFx* fx;
            std::int64_t from, to;                    // desde el primero hasta el final del último
        };

        struct RtSend
        {
            int bus;                                   // posición del bus
            SendControls* controls;
            int output = 0;                            // Send::output
        };

        struct RtLane
        {
            AutomationTarget target;
            int item;                                  // envío: identificador del bus; pedal: su uid
            int param;                                 // pedal: posición del mando
            AutomationShape shape;
            std::vector<AutomationPoint> points;
            std::shared_ptr<std::atomic<bool>> touched;
            std::atomic<float>* level;                 // envío: su mando
        };
        static std::vector<RtLane> realtimeLanes (const std::vector<AutomationLane>& lanes, const fx::EffectChain& chain,
                                                  const std::vector<Send>* sends, const instruments::Instrument* instrument = nullptr);

        struct RtTrack
        {
            int trackId = 0;
            TrackSource source = TrackSource::none;
            int inputChannel = 0;
            bool stereoInput = false;
            TrackControls* controls = nullptr;
            fx::EffectChain* chain = nullptr;
            std::vector<RtSegment> segments;
            MidiInstrument* midi = nullptr;            // pistas MIDI
            MidiEffectSettings midiEffects;
            int inputPort = 0, midiChannel = 0;        // teclado que toca en ella (0: todos; -1: el elegido no está) y canal (0: todos)
            bool external = false;                     // sus notas van a un equipo de fuera
            int outputPort = 0;                        // (0: no está conectado)
            int outputChannel = 0;                     // 0..15
            bool instrumentToo = true;
            std::vector<ScheduledMidi> midiEvents;     // notas de sus tomas, en muestras del proyecto
            bool frozen = false;                       // sus trozos son ya el resultado de los pedales
            int output = -1;                           // posición del bus por el que sale (-1 = máster)
            std::vector<RtSend> sends;
            std::vector<RtLane> lanes;
            std::vector<RtClipFx> clipFx;
            std::vector<TrackControls*> masters;       // carpetas y VCA que mandan en ella

            bool isBus() const noexcept { return source == TrackSource::bus; }
            bool isControl() const noexcept { return source == TrackSource::folder || source == TrackSource::vca; }
            bool isSilenced() const noexcept
            {
                return controls->mute.load() || std::any_of (masters.begin(), masters.end(), [] (const TrackControls* m) { return m->mute.load(); });
            }
            float controlGain() const noexcept
            {
                float gain = 1.0f;
                for (const auto* m : masters)
                    gain *= m->volume.load();
                return gain;
            }
            int latency() const noexcept { return frozen ? 0 : chain->latencySamples(); }
        };

        struct Arrangement
        {
            std::vector<RtTrack> tracks;
            std::vector<std::shared_ptr<const ClipData>> clips;        // las mantiene vivas
            std::vector<std::shared_ptr<TrackControls>> controls;
            std::vector<std::shared_ptr<fx::EffectChain>> chains;
            std::vector<std::shared_ptr<MidiInstrument>> instruments;
            std::vector<std::shared_ptr<SendControls>> sends;
            std::vector<std::shared_ptr<ClipFx>> clipFx;
            std::vector<RtLane> masterLanes;
            TempoMap tempo;
            bool hasBuses = false;
            bool hasAutomation = false;
            int chunkSize() const noexcept { return hasAutomation ? automationChunk : maxChunk; }
        };

        struct Take
        {
            int trackId = 0;
            TrackSource source = TrackSource::none;
            juce::File file;
            int channels = 1;
            std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
            std::atomic<std::int64_t> written { 0 };
            std::atomic<bool> overflow { false };
            std::int64_t pendingSilence = 0;    // muestras perdidas (disco lento) que se escriben como silencio (hilo de audio)
            std::int64_t latency = 0;
            std::int64_t placedStart = 0;       // dónde empieza la toma en el proyecto (ya compensada)
            std::int64_t writeEnd = std::numeric_limits<std::int64_t>::max();   // tiempo de grabación en que deja de escribir
            std::int64_t skipRemaining = 0;     // muestras del principio que no se escriben (la latencia que cae antes del 0; hilo de audio)
            juce::File sidecar;                 // ficha .amttoma junto al WAV mientras la toma no está en el proyecto

            // Tomas MIDI (no hay archivo hasta el final): mensajes con su posición del proyecto
            struct MidiMessage { std::int64_t position; std::uint8_t status, data1, data2; };
            std::vector<MidiMessage> midiMessages;      // reservado al empezar; el audio no pasa de la capacidad
            std::atomic<std::size_t> midiCount { 0 };
            std::atomic<std::int64_t> lastPosition { 0 };
        };

        struct RecordSession
        {
            RecordMode mode = RecordMode::normal;
            std::int64_t recordStart = 0;       // primera muestra del proyecto que se graba
            std::int64_t from = 0, to = 0;      // el tramo (punch y loopTakes)
            // Tiempo de grabación: igual que la posición del proyecto, pero sin volver atrás en cada
            // vuelta del bucle (hilo de audio)
            std::int64_t time = 0;
            /** En este trozo se graba (las pistas armadas no reproducen lo que tenían). */
            bool capturing (int n) const noexcept { return time + n > recordStart && (mode != RecordMode::punch || time < to); }
            std::vector<std::unique_ptr<Take>> takes;    // mismo orden que Arrangement::tracks (nullptr = no graba)
        };

        /** Vuelta grabada: cuándo empezó (tiempo de grabación), dónde va en el proyecto y cuánto dura. */
        struct RecordedPass { std::int64_t time, start, length; };
        static std::vector<RecordedPass> recordedPasses (const RecordSession& session, std::int64_t endTime);

        /** Señales de las pistas ya procesadas en este trozo, para los sidechain (hilo lector). */
        class TrackKeys final : public fx::KeySource
        {
        public:
            TrackKeys (const Arrangement& a, const juce::AudioBuffer<float>& b, const std::vector<float>& zeros) noexcept
                : arrangement (a), buffer (b), silence (zeros) {}
            void getKey (int trackId, int numSamples, const float*& left, const float*& right) const noexcept override;
            TrackSet ready;              // pistas (por posición) cuya señal ya está en 'buffer'
        private:
            const Arrangement& arrangement;
            const juce::AudioBuffer<float>& buffer;
            const std::vector<float>& silence;
        };

        /** Orden de proceso de las pistas: las que mandan en un sidechain, antes que las que las siguen. */
        struct ProcessOrder
        {
            std::array<int, maxTracks> index {};
            int count = 0;
            TrackSet keys;               // pistas a las que sigue alguien
            TrackSet wanted;             // las que se procesan
        };
        /**
            Retardo entre la salida de los pedales de cada pista y el máster, por el camino más lento (los pedales
            de los buses). Las pistas leen adelantadas eso además de lo suyo, y cada conexión más corta se retrasa
            la diferencia: todo llega a la vez.
        */
        using PathDelays = std::array<int, maxTracks>;
        static PathDelays pathDelays (const Arrangement& arrangement, const ProcessOrder& all) noexcept;
        /** Lo más que lee adelantada una pista (muestras). */
        static std::int64_t longestTrackLatency (const Arrangement* arrangement) noexcept;
        static ProcessOrder processOrder (const Arrangement& arrangement, int onlyTrack, const TrackSet& onlyThese = {}) noexcept;
        /** Con alguna pista en solo: qué pistas llevan algo en solo desde arriba y cuáles van a un bus en solo. */
        struct SoloFlow { TrackSet fromAbove, below; };
        static SoloFlow soloFlow (const Arrangement& arrangement, const ProcessOrder& all, const TrackSet& soloed) noexcept;

        /** Lo particular de una exportación por separado. */
        struct OfflineScope
        {
            bool ignoreSolo = false;
            TrackSet soloed;                                // en vez de los solos de las pistas
            TrackSet wanted;                                // pistas que hacen falta (vacío: todas)
            TrackSet keyBuses;                              // buses que solo hacen falta para un sidechain
            juce::AudioBuffer<float>* split = nullptr;      // lo que cada pista o bus manda al máster, aparte
            bool splitAll = false;                          // también lo que va a un bus
        };
        OfflineScope scopeFor (const Arrangement& arrangement, const TrackSet& soloed) const noexcept;

        // Calcular pistas a la vez (solo al exportar): su instrumento, sus tomas y sus pedales
        /** 'running': la canción suena (o se está calculando). El mapa tiene que seguir vivo mientras se use. */
        SongPlace transportAt (const TempoMap& map, std::int64_t pos, bool running = true, bool live = false) const noexcept;
        /** Dónde empezar a calcular para que en 'from' todo suene como en la canción entera. */
        std::int64_t renderStart (const Arrangement& arrangement, std::int64_t from, std::int64_t preroll, int chunk) const noexcept;
        /** Coloca los LFO donde estarían después de tantas muestras (audio en pausa). */
        void advanceForRender (std::int64_t samples) noexcept;
        std::atomic<double> clipsSampleRateRt { 48000.0 };
        void renderTrackSource (const RtTrack& track, const TempoMap& tempo, const fx::KeySource& keys, float* left, float* right, int n,
                                std::int64_t pos, int ahead) noexcept;
        TrackSet renderAhead (const Arrangement& arrangement, const ProcessOrder& order, const PathDelays& ahead,
                                   const fx::KeySource& keys, int n, std::int64_t pos) noexcept;
        int renderThreads = 0;
        std::unique_ptr<WorkerPool> renderPool;
        TrackSet independentTracks;                         // las que no dependen de otra ni llevan plugins
        juce::AudioBuffer<float> aheadBuffer;
        void applyAutomation (const RtTrack& track, std::int64_t pos, int numSamples) noexcept;
        /** Pedales y volumen general, con su automatización. */
        void processMaster (const Arrangement* arrangement, float* left, float* right, int n, std::int64_t pos, bool isPlaying) noexcept;
        /** Pone a cero la mezcla antes y después de calcularla sin tiempo real (audio en pausa). */
        void resetForRender() noexcept;
        bool pauseForRender();
        juce::String resumeAfterRender();         // un error si alguna toma no se pudo leer

        void rebuildArrangement();
        juce::StringArray replaceChain (int trackIndex, const juce::XmlElement& chainXml);
        void pushUndo (const juce::String& description);
        Track* trackForEdit (int trackIndex, int clipIndex);
        void processChunk (const Arrangement* arrangement, RecordSession* session,
                           const float* const* inputs, int numInputs, int inputOffset, const LiveSources& live,
                           float* left, float* right, int n, std::int64_t pos, bool isPlaying,
                           bool forExport, int& used, int onlyTrack = -1, bool beforeFader = false,
                           const OfflineScope* scope = nullptr) noexcept;
        void readSegments (const RtTrack& t, float* left, float* right, int destOffset, std::int64_t readPos, int n, bool canWait) noexcept;
        /** Suma un trozo seguido de una toma: 'source', posición en 'audio'; 'from', en la canción. */
        static void mixSegment (const RtSegment& s, const juce::AudioBuffer<float>& audio, std::int64_t source, float* left, float* right,
                                std::int64_t from, int count) noexcept;
        /** Lee las tomas de una pista con fundidos donde la lectura arranca, se para o salta. */
        void readTrackDeclicked (const RtTrack& t, const TempoMap& tempo, float* left, float* right, int n, std::int64_t pos, int ahead, bool reading) noexcept;
        /** Pasa las notas del bloque (mi.buffer) por los efectos MIDI de la pista. Devuelve el búfer con el resultado. */
        juce::MidiBuffer& applyMidiEffects (const RtTrack& t, int n, std::int64_t readPos, const TempoMap& tempo, bool songRuns) noexcept;
        void processMidiTrack (const RtTrack& t, Take* take, const LiveSources& live, float* left, float* right, int n,
                               std::int64_t pos, int ahead, std::int64_t recordTime, bool playClips, bool forExport,
                               const TempoMap& tempo, bool songRuns, bool heard = true) noexcept;
        /** Manda al equipo de fuera los mensajes de 'buffer'. 'delay' (muestras): lo que falta para que se oigan; negativo, ya. */
        void sendOutside (const RtTrack& t, const juce::MidiBuffer& buffer, int blockOffset, int delay, bool heard) noexcept;
        /** Al empezar a leer en otro sitio: el valor que tendrían ahí los controladores y las notas en su tono. */
        void chaseExpression (const RtTrack& t, juce::MidiBuffer& buffer, std::int64_t readPos) noexcept;
        void addScheduledMidi (const RtTrack& t, juce::MidiBuffer& buffer, int destOffset, std::int64_t readPos, int n) noexcept;
        std::shared_ptr<MidiInstrument> createMidiInstrument() const;
        void loadTrackInstrument (int trackId, const InstrumentRef& ref, juce::MemoryBlock state);
        /** Cambia el instrumento sin apuntarlo en el historial. El de antes no se toca: es el que vuelve al deshacer. */
        void swapInstrument (int index, std::unique_ptr<instruments::Instrument> instrument, const InstrumentRef& ref, bool drumChannel);
        /** Los instrumentos que solo están en el historial ocupan memoria: se quedan cargados unos pocos y los demás se vuelven a cargar si hacen falta. */
        void parkOldInstruments();
        static constexpr size_t maxSpareInstruments = 3;
        juce::String writePendingMidi();
        juce::File uniqueMidiFile (const juce::String& baseName) const;
        void renderClick (float* const* outputs, int numOutputs, int offset, int n, std::int64_t pos) noexcept;
        void finishRecording();
        /** Tomas ya cerradas que se cargan en un hilo aparte (ver completeRecording). */
        struct PendingTakes
        {
            std::unique_ptr<RecordSession> session;
            double sampleRate = 0.0;
            std::vector<std::shared_ptr<ClipData>> loaded;     // por toma (nullptr = no se pudo o no es de audio)
            std::vector<juce::String> errors;
            std::thread worker;
            std::atomic<bool> done { false };
        };
        std::unique_ptr<PendingTakes> pendingTakes;
        void integrateTakes (PendingTakes& pending);
        static void writeTakeSidecar (const juce::File& sidecar, int trackId, const juce::String& trackName,
                                      std::int64_t start, double sampleRate);
        juce::String restoreFromXml (const juce::XmlElement& xml);
        /** Lo que hay que cargar aparte después de leer una pista: plugins e instrumentos de la biblioteca. */
        struct PendingLoads
        {
            std::vector<std::pair<int, std::vector<fx::EffectChain::PendingPlugin>>> plugins;
            std::vector<std::tuple<int, InstrumentRef, juce::MemoryBlock>> instruments;
        };
        /** Entrada, mandos, pedales e instrumento de un elemento TRACK (o de un preset de pista). 't' ya tiene su id. */
        void readTrackSettings (Track& t, const juce::XmlElement& tx, PendingLoads& pending);
        void startLoads (PendingLoads pending);
        PendingLoads clonedPlugins;          // plugins de los pedales de toma copiados: se cargan al publicar
        juce::String startNewProject (const juce::File& folder);
        std::unique_ptr<juce::XmlElement> createXml() const;
        double projectSampleRate() const noexcept;
        int  nextClipId() { return ++lastClipId; }
        juce::File audioFolder() const { return projectFolder.getChildFile ("Audio"); }
        juce::File uniqueAudioFile (const juce::String& baseName) const;
        /** Carga los plugins de una cadena: la de la pista con ese id, o la del máster (masterId). */
        void restorePlugins (int trackId, std::vector<fx::EffectChain::PendingPlugin> pending);
        static constexpr int masterId = -1;
        static constexpr int clipFxOwner = -1000;      // los pedales de toma: clipFxOwner - PlacedClip::fx
        static juce::Colour colourForIndex (int index);

        // Modelo (hilo de interfaz)
        std::vector<Track> tracks;
        std::shared_ptr<fx::EffectChain> masterChain = std::make_shared<fx::EffectChain>();
        Clipboard clipboard;
        std::map<int, std::shared_ptr<ClipData>> clips;
        juce::File projectFolder;
        juce::Time projectFileTime;            // project.xml tal como lo dejó este motor (para ver cambios de fuera)
        juce::int64 projectFileSize = -1;
        void rememberProjectFile();
        bool dirty = false;
        int lastTrackId = 0, lastClipId = 0;
        double clipsSampleRate = 0.0;
        juce::StringArray warnings;

        /** Valores de los mandos de una pista: Track los comparte entre fotos, así que se guardan aparte. */
        struct MixState
        {
            struct SendState { float level; bool preFader; };
            float volume = 0.8f, pan = 0.0f;
            bool mute = false, solo = false;
            std::vector<SendState> sends;             // en el orden de Track::sends
            fx::EffectChain::State chain;
            std::vector<float> instrument;            // mandos del sintetizador incluido
            int program = -1, drumKit = -1;           // del instrumento MIDI
            bool drumChannel = false;
        };
        struct Snapshot
        {
            juce::String description;
            std::vector<Track> tracks;
            std::vector<MixState> mix;                // una por pista
            std::vector<Marker> markers;
            std::vector<AutomationLane> masterAutomation;
            fx::EffectChain::State masterChain;
            float masterVolume = 1.0f;
            TempoMap tempoMap;
            std::int64_t loopStart = 0, loopEnd = 0;
            std::vector<TrackGroup> groups;
            std::map<int, std::pair<std::shared_ptr<ClipFx>, fx::EffectChain::State>> clipFx;
        };
        Snapshot captureSnapshot (const juce::String& description) const;
        void restoreSnapshot (Snapshot snapshot);
        /** Corrige un mando en una foto que se hizo después de moverlo. */
        void setInSnapshot (Snapshot& snapshot, int trackIndex, const AutomationId& id, float value) const;
        juce::String lastMixerKey;
        juce::uint32 lastMixerTime = 0;

        std::vector<Marker> markers;
        std::vector<AutomationLane> masterAutomation;
        TempoMap tempoMap;                            // hilo de interfaz (el audio usa tempoMapRt)
        bool midiFollowsTempo = false;
        AudioTempo audioTempo = AudioTempo::ask;
        std::atomic<int> systemLatency { 0 };
        std::atomic<bool> recordsDrums { false };
        void publishTempoMap();

        std::vector<AutomationLane>* automationOf (int trackIndex) noexcept;
        /** Volumen, panorama, silencio y envíos (sin los pedales). */
        std::vector<AutomationInfo> getMixerControls (int trackIndex) const;
        fx::EffectChain* chainOf (int trackIndex) const noexcept;
        bool automationWrite = false;
        /** Mando que se está escribiendo. */
        struct Gesture
        {
            int trackId = 0;                          // 0 = máster
            AutomationId id;
            float before = 0.0f;                      // dónde estaba el mando, para deshacer
            bool moved = false;
            std::int64_t from = 0;
            std::vector<AutomationPoint> recorded;
        };
        std::vector<Gesture> gestures;
        std::int64_t audiblePosition() const noexcept;
        void setControlValue (int trackIndex, const AutomationId& id, float value);
        void writeGesturePoint (Gesture& gesture, float value);
        void commitGesture (Gesture& gesture);
        void dropBusReferences (int busId);

        // --- Carpetas, VCA, grupos, carriles y pedales de toma (StudioTracks.cpp)
        std::vector<TrackGroup> trackGroups;
        bool groupsActive = true;
        int lastGroupId = 0, lastClipUid = 0, lastClipGroup = 0, lastClipFx = 0;
        std::map<int, std::shared_ptr<ClipFx>> clipFx;        // por PlacedClip::fx
        std::map<int, int> auditioned;                        // Track::id -> carril que se oye entero
        /** Carpetas y VCA que mandan en una pista, sin repetir. */
        std::vector<int> controllersOf (int trackIndex) const;
        /** Quita lo que apunta a una pista que ya no está. Lo que iba en una carpeta pasa a la de fuera. */
        void dropTrackReferences (const Track& removed);
        /** Cada pista detrás de su carpeta; las que apuntan a algo que no lo es, fuera. */
        void tidyFolders();
        /** Da identidad a las tomas nuevas, y a cada pista sus propios pedales de toma. */
        void adoptClips();
        /** Copia de los pedales de una toma. Devuelve su número. */
        int cloneClipFx (const ClipFx& source);
        /** Alargar una toma MIDI más allá de su final: no hay audio que se acabe, así que crece. */
        bool growsMidi (const TrackClip& current, const TrackClip& edited) const;
        TrackClip grownMidi (const TrackClip& current, const TrackClip& edited, const juce::String& trackName);
        TrackClip fittedEdit (const TrackClip& current, TrackClip edited) const;
        void shiftLanes (Track& track, std::int64_t pivot, std::int64_t delta);
        /** Copias para otro sitio: sin identidad y con grupos nuevos. */
        void renewCopies (std::vector<TrackClip>& copies, std::map<int, int>& newGroups, std::map<int, int>& newFx);
        /** Mueve la automatización de una pista al cerrar o abrir hueco. */
        void shiftAutomation (Track& track, std::int64_t pivot, std::int64_t delta);
        void rippleAfter (std::int64_t pivot, std::int64_t delta, const std::set<int>& trackIndexes, Ripple ripple, const std::vector<int>& except);
        void changed();
        std::vector<int> mixGroupOf (int trackIndex) const;
        std::map<int, float> linkBase;                        // Track::id -> volumen al empezar a mover el de su grupo
        void beginOneGesture (int trackIndex, const AutomationId& id);
        void endOneGesture (int trackIndex, const AutomationId& id);
        int undoPushes = 0;                                   // para juntar en un paso lo de un grupo
        void moveOneControl (int trackIndex, const AutomationId& id, float value, const juce::String& undoKey);
        /** Hilo de audio: suma los pedales de toma de una pista a partir de 'readPos'. */
        void processClipFx (const RtTrack& t, const TempoMap& tempo, float* left, float* right, int n, std::int64_t readPos, bool canWait) noexcept;
        void stopClipFx (const RtTrack& t) noexcept;
        void stopClipFx (ClipFx& fx) const noexcept;
        void fadeClipTails (const RtTrack& t, float* left, float* right, int n) noexcept;
        /** Lee de la toma desde 'source' y lo pasa por sus pedales; el resultado queda en fx.buffer. */
        void feedClipFx (const RtTrack& t, ClipFx& fx, int n, std::int64_t source, bool canWait) noexcept;
        void runClipFx (const RtTrack& t, ClipFx& fx, float* left, float* right, int n, std::int64_t source, bool canWait) noexcept;
        /** Un trozo de la canción de un solo segmento. */
        void readSegment (const RtSegment& s, float* left, float* right, std::int64_t readPos, int n, bool canWait) noexcept;
        bool dependsOn (int trackId, int otherId) const;
        RecordMode recordMode = RecordMode::normal;
        void sortMarkers();
        std::vector<Snapshot> undoStack, redoStack;

        juce::AudioFormatManager formats;
        juce::TimeSliceThread writerThread { "AMT grabacion" };
        PluginLoader pluginLoader;
        InstrumentLoader instrumentLoader;
        bool fullPathsInBackups = false;      // al abrir había rutas completas: al guardar se quitan también de las copias
        std::set<int> pendingAudio;         // tomas estiradas por el tempo sin su WAV: se escribe al guardar, si se usan
        std::set<int> looseAudio;           // las que tienen WAV pero aún no están en un proyecto guardado
        juce::String writePendingAudio();
        void dropLooseAudio();
        juce::String changeTempoMap (const TempoMap& map, const juce::String& description, TempoAudioPlan& plan);
        std::set<int> pendingMidi;          // tomas MIDI cuyo .mid aún no se ha escrito
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        // Compartido con el hilo de audio
        RtPublisher<Arrangement> arrangement;
        RtPublisher<RecordSession> recordSession;
        RtPublisher<TempoMap> tempoMapRt;
        juce::CriticalSection prepareLock;

        std::atomic<double> sampleRate { 0.0 };
        std::atomic<int> blockSize { 512 };
        std::atomic<bool> running { false };
        std::atomic<int> inputLatency { 0 }, outputLatency { 0 };
        std::atomic<double> latencyOffsetMs { 0.0 };

        std::atomic<bool> clickEnabled { true };
        std::atomic<bool> streamFromDisk { true };
        std::atomic<bool> recordFloat { true };          // tomas en coma flotante de 32 bits (no se recortan por encima de 0 dB)
        std::atomic<bool> deviceInterrupted { false };   // el dispositivo se paró (se mira al grabar)
        std::atomic<int> panLaw { static_cast<int> (PanLaw::balance) };
        std::atomic<int> clickOutputPair { 0 };
        std::atomic<float> clickVolume { 0.7f };
        std::atomic<int> countInBars { 1 };
        std::atomic<float> masterVolume { 1.0f };
        std::atomic<bool> loopEnabled { false };
        std::atomic<std::int64_t> loopStart { 0 }, loopEnd { 0 };
        float masterGain = 1.0f;   // hilo de audio

        enum class Command { none, play, stop, locate };
        std::atomic<int> command { 0 };
        std::atomic<std::int64_t> commandPosition { 0 };
        std::atomic<bool> commandRecord { false }, commandRecordLoop { false };

        std::atomic<bool> playing { false };
        std::atomic<std::int64_t> position { 0 };
        std::atomic<bool> recordSessionLoops { false };          // se está grabando por tomas en bucle
        static constexpr int diskWaitMs = 250;                   // lo más que se espera al disco antes de sonar
        std::atomic<std::int64_t> playStart { 0 };
        std::atomic<std::int64_t> recordStartPos { 0 };
        bool recordingActive = false;     // hilo de audio
        bool recordingLoop = false;       // hilo de audio: se graba dando vueltas al tramo
        /** Hilo de audio: el transporte da vueltas al tramo (al reproducir, si el bucle está activo; al grabar, solo por tomas). */
        bool loopsNow() const noexcept { return recordingActive ? recordingLoop : loopEnabled.load(); }

        std::atomic<bool> monitorMono { false }, monitorDim { false };
        std::atomic<float> correlation { 1.0f };
        float monoAmount = 0.0f, dimGain = 1.0f;                       // hilo de audio
        double sumLL = 0.0, sumRR = 0.0, sumLR = 0.0;                  // hilo de audio
        void processMonitor (float* left, float* right, int n) noexcept;

        std::atomic<bool> suspended { false };
        std::atomic<bool> exporting { false };
        bool structureLocked() const noexcept { return isRecording() || exporting.load(); }
        std::atomic<bool> processing { false };

        // Lo tocado sin grabar (Capturar). El reloj y los contadores son del hilo de audio
        midi::MidiCapture midiCapture;
        std::int64_t captureClock = 0;
        std::uint16_t captureSession = 0, capturePass = 0;
        void captureLiveMidi (const LiveSources& live, int from, int count, std::int64_t pos, bool isPlaying) noexcept;

        // Teclados y equipos MIDI
        MidiPortFinder midiPortFinder;
        midi::MidiSink* midiSink = nullptr;
        bool midiPortsStale = false;
        std::vector<std::pair<int, int>> outsideChannels;     // salida y canal que usa cada pista
        midi::ClockOut clockOut;                               // hilo de audio
        std::atomic<int> midiInputDelay { 0 };
        bool playHeld = false;                                 // hilo de audio

        dsp::StereoTap masterTap;
        std::array<std::atomic<float>, 2> masterPeaks {};
        dsp::LoudnessMeter meter;   // hilo de audio
        std::atomic<double> loudMomentary { dsp::LoudnessMeter::silence }, loudShort { dsp::LoudnessMeter::silence },
                            loudIntegrated { dsp::LoudnessMeter::silence }, loudPeak { dsp::LoudnessMeter::silence };
        std::atomic<bool> meterReset { false };

        // Metrónomo del estudio (hilo de audio, búferes creados en prepare)
        std::vector<float> clickAccent, clickBeat;
        const std::vector<float>* clickVoice = nullptr;
        int clickVoicePos = 0;
        bool countingIn = false;               // compases de cuenta previa antes de grabar (hilo de audio)

        // Búferes de trabajo (reservados en el constructor)
        juce::AudioBuffer<float> trackBuffer { 2, maxChunk };
        juce::AudioBuffer<float> declickBuffer { 4, maxChunk };      // lectura nueva (0-1) y cola (2-3)
        std::vector<float> declickGain = std::vector<float> (static_cast<size_t> (maxChunk), 1.0f);
        std::atomic<int> declickLength { 240 };
        juce::AudioBuffer<float> mixBuffer { 2, maxChunk };
        juce::AudioBuffer<float> keyBuffer { 2 * maxTracks, maxChunk };   // señal de cada pista que manda en un sidechain
        juce::AudioBuffer<float> busBuffer { 2 * maxTracks, maxChunk };   // lo que va llegando a cada bus
        juce::AudioBuffer<float> sendBuffer { 2, maxChunk };
        std::vector<float> zeroBlock = std::vector<float> (static_cast<size_t> (maxChunk), 0.0f);

        // Tomas largas, desde el disco. Lo último: su hilo consulta dónde va la canción, así que se para lo primero
        int missesReported = 0;
        void updateDiskSpans();
        void keepOnDisk (ClipData& clip) const;
        /** Los archivos que no se han podido leer desde la última vez, o vacío. */
        juce::String takeDiskFailures();
        void trimDiskReserve();
        DiskStreamer disk;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioEngine)
    };

    const char* sourceLabel (TrackSource source) noexcept;
}
