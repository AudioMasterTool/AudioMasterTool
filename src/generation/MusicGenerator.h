#pragma once

#include "generation/MusicModelStore.h"
#include "studio/StudioEngine.h"
#include "theory/MusicTheory.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace amt::generation
{
    constexpr double musicRate = 48000.0;
    /** Lo que admite el modelo, en segundos. */
    constexpr double shortestMusic = 10.0, longestMusic = 600.0;

    enum class MusicMode
    {
        cover,      // toca de nuevo un audio (el de unas pistas) con otro sonido
        create,     // hace música solo con la descripción
        redo        // rehace un trozo de un audio y deja lo demás igual
    };
    const char* musicModeKey (MusicMode mode) noexcept;

    struct MusicRequest
    {
        MusicMode mode = MusicMode::cover;
        juce::String style;                     // en inglés va mejor: así se entrenó
        juce::AudioBuffer<float> source;        // cover: estéreo a 48 kHz
        juce::String lyrics;                    // vacía: instrumental. Con [verse], [chorus]... entre las líneas si se quiere
        juce::String language = "es";           // de la letra
        double redoFrom = 0.0, redoTo = 0.0;    // redo: el trozo, en segundos desde el principio de la fuente
        juce::String sourceName;                // cover: el archivo del que sale, si no son pistas (para la ficha)
        double seconds = 30.0;                  // create: cuánto dura (cover: lo que la fuente)
        double fidelity = 0.5;                  // 0..1: cuánto manda la fuente en la estructura (redo: cuánto se parece a lo de alrededor)
        double melodyHold = 0.15;               // 0..1: cuánto queda de su sonido al empezar
        std::vector<juce::uint32> seeds;        // una toma por semilla
        double bpm = 0.0;                       // 0: no se dice
        juce::String key;                       // "A minor", o vacío
        int beatsPerBar = 0;
    };

    struct MusicTake
    {
        juce::AudioBuffer<float> audio;         // estéreo a 48 kHz, justo lo que dura el tramo (redo: solo el trozo)
        juce::uint32 seed = 0;
        double offsetMs = 0.0;                  // desfase medido con la fuente
        bool aligned = false;                   // true si se ha corregido
        double driftMs = 0.0;
        double confidence = 0.0;
        double gainDb = 0.0;                    // para que suene igual de fuerte que la fuente
    };

    struct GpuInfo
    {
        int index = 0;
        juce::String name;
        juce::int64 totalBytes = 0, freeBytes = 0;
    };
    /** La tarjeta con más memoria de las que ve el motor (bloquea un par de segundos). */
    std::optional<GpuInfo> findGpu (const juce::File& engine, juce::String& error);
    /** Lo que responde el motor a --list-devices --json. */
    std::optional<GpuInfo> bestGpuIn (const juce::String& json);

    struct MusicReport
    {
        std::function<void (const juce::String& stage)> stage;      // "loading", "generating"
        std::function<bool (double)> progress;                      // 0..1; false para cancelar
    };

    /** La tonalidad como la entiende el modelo: "A minor", "F# major". */
    juce::String musicKey (const theory::Key& key);
    /** Un trozo de un audio, listo para el modelo (estéreo a 48 kHz). Se acorta si el audio acaba antes. */
    juce::AudioBuffer<float> sourceFrom (const juce::AudioBuffer<float>& audio, double sampleRate, double fromSeconds, double seconds);

    constexpr int longestLyrics = 4000;                     // letras (caracteres)
    constexpr double shortestRedo = 1.0;                    // segundos
    constexpr double redoContext = 30.0;                    // lo que oye el modelo a cada lado del trozo, como mucho
    struct LyricsLanguage { const char* code; const char* name; };
    /** Los idiomas de la letra que se ofrecen. */
    const std::vector<LyricsLanguage>& lyricsLanguages();

    struct TempoFit
    {
        juce::AudioBuffer<float> audio;         // estirado: sus pulsos caen en los de la canción
        double bpm = 0.0;                       // el que tenía
        double ratio = 1.0;                     // cuánto dura respecto a antes
        juce::String error;                     // no se le encuentra un pulso claro
    };
    /**
        Ajusta un audio (a musicRate) al tempo de la canción: busca sus pulsos y los lleva a los de la canción desde
        'positionSeconds', donde se va a poner, aunque el tempo de una u otra varíe. Elige el doble o la mitad si se
        estira menos. Bloquea.
    */
    TempoFit fitToTempo (const juce::AudioBuffer<float>& audio, const studio::TempoMap& map, double positionSeconds);

    /** Vacío si la petición se puede hacer. */
    juce::String checkRequest (const MusicRequest& request);

    /**
        Genera las tomas (hilo de trabajo). Si el motor falla a medias, 'takes' trae las que ya estaban y
        'warning' dice qué ha pasado; solo devuelve error si no hay ninguna.
    */
    juce::String generateMusic (const MusicInstall& install, const MusicRequest& request, std::vector<MusicTake>& takes,
                                juce::String& warning, const MusicReport& report);

    /** Lo que recibe el motor (--request-sequence). */
    juce::String requestJson (const MusicRequest& request, const juce::File& source);

    // --- En el proyecto -------------------------------------------------------------------------------
    /** Junto al WAV de cada toma: con qué se hizo, para saberlo y poder repetirla (.amtia). */
    juce::File musicSidecar (const juce::File& audioFile);
    bool isGeneratedTrack (const studio::StudioEngine& engine, int track);

    /** Pistas que se usan si no se dice cuáles: las que suenan, sin los buses ni lo que ya hizo la IA. */
    std::vector<int> defaultSourceTracks (studio::StudioEngine& engine);

    /** Audio de esas pistas en el tramo, sin el máster, listo para el modelo. Bloquea: con un motor aparte o el estudio parado. */
    juce::String renderSource (studio::StudioEngine& engine, const std::vector<int>& tracks, const studio::StudioEngine::RenderRange& range,
                               juce::AudioBuffer<float>& out, const std::function<bool (double)>& keepGoing);

    struct PlacedMusic { juce::String name; int track = -1; };
    /**
        Pone las tomas en pistas nuevas (nunca encima de otras): la primera suena si 'muteSources' silencia las
        de origen o si es música nueva (create); si no, nacen todas en silencio para no oír lo mismo dos veces.
    */
    juce::String placeMusic (studio::StudioEngine& engine, const std::vector<MusicTake>& takes, const MusicRequest& request, const MusicModel& model,
                             const juce::String& name, std::int64_t position, const std::vector<int>& sourceTrackIds, bool muteSources,
                             std::vector<PlacedMusic>& placed);

    /** El trozo de una toma que se va a rehacer, con lo de alrededor para que el modelo lo siga. */
    struct RedoPlan
    {
        juce::AudioBuffer<float> source;        // a musicRate
        double from = 0.0, to = 0.0;            // segundos dentro de 'source'
        std::int64_t position = 0;              // dónde va el trozo en la canción (muestras del proyecto)
    };
    /** 'from' y 'to', en muestras de la canción. Lee la toma: bloquea. */
    juce::String planRedo (const studio::ClipData& data, const studio::PlacedClip& clip, std::int64_t from, std::int64_t to, RedoPlan& plan);
    /** Pone las tomas rehechas encima de la suya, en la misma pista: suena la primera y las demás quedan debajo. Un paso de deshacer. */
    juce::String placeRedo (studio::StudioEngine& engine, const std::vector<MusicTake>& takes, const MusicRequest& request, const MusicModel& model,
                            int track, std::int64_t position);
}
