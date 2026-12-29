#pragma once

#include "studio/MidiSequence.h"
#include "studio/TempoMap.h"

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <vector>

/**
    Una canción sin nada propio de este programa: lo que se intercambia con otros (DAWproject, AAF). Sale de un proyecto
    guardado en disco y vuelve a serlo; no toca el motor. Los tiempos van en segundos. Todo bloquea (hilo de trabajo).
*/
namespace amt::exchange
{
    /** Avance de 0 a 1; devuelve false para cancelar. */
    using KeepGoing = std::function<bool (double progress)>;

    struct CurvePoint
    {
        double seconds = 0.0, value = 0.0;
        bool hold = false;                  // se queda en su valor hasta el siguiente (si no, va en recta)
        bool operator== (const CurvePoint&) const = default;
    };
    using Curve = std::vector<CurvePoint>;
    /** Valor en un momento (plana antes del primer punto y después del último). */
    double curveAt (const Curve& curve, double seconds) noexcept;

    struct Device
    {
        enum class Kind { vst3, eq, compressor, gate, limiter };
        Kind kind = Kind::vst3;
        juce::String name;
        bool instrument = false, bypassed = false;
        // VST3
        juce::String classId;               // las 32 cifras de su clase (vacío: no se sabe)
        juce::String identifier;            // el de este programa (vacío: no está instalado)
        juce::MemoryBlock state;            // como lo guarda este programa
        // Pedales con equivalente en otros programas: mando -> valor, con los nombres de aquí
        std::map<juce::String, double> values;
        /** Mando -> curva. En un VST3, de 0 a 1. */
        std::map<juce::String, Curve> automation;
    };

    struct Clip
    {
        juce::String name;
        juce::File file;                    // audio (vacío: son notas)
        double start = 0.0, offset = 0.0, length = 0.0, fadeIn = 0.0, fadeOut = 0.0, gainDb = 0.0;
        studio::MidiSequence midi;          // lo que suena, desde 0
        /** Estirada en el otro programa: segundos desde el principio de la toma -> segundos del archivo. */
        std::vector<std::pair<double, double>> warp;
        bool isMidi() const noexcept { return file == juce::File(); }
        double end() const noexcept { return start + length; }
    };

    struct Send
    {
        int bus = 0;
        double level = 0.0;
        bool preFader = false;
        Curve automation;
    };

    struct Track
    {
        enum class Kind { audio, midi, bus, folder };
        Kind kind = Kind::audio;
        int id = 0;                         // 1 o más
        juce::String name;
        juce::Colour colour { 0xff6a8caf };
        double volume = 1.0, pan = 0.0;     // 0..1,5 y -1..1
        bool mute = false, solo = false, stereo = true, drums = false;
        int folder = 0, output = 0;         // Track::id (0: ninguna / el máster)
        std::vector<Send> sends;
        std::vector<Device> devices;
        std::vector<Clip> clips;            // sin pisarse
        Curve volumeCurve, panCurve, muteCurve;
    };

    struct Marker { double seconds = 0.0; juce::String name; };

    struct Song
    {
        juce::String title;
        studio::TempoMap tempo { 120.0, 4 };
        std::vector<Marker> markers;
        bool audioFollowsTempo = true;      // falso: no se sabe a qué tempo está lo grabado
        Track master;                       // solo volumen, pedales y curvas
        std::vector<Track> tracks;
        double length() const noexcept;
    };

    /** Lo que se le cuenta al usuario al acabar: lo que no se ha podido llevar tal cual. */
    struct Report
    {
        int tracks = 0, clips = 0, plugins = 0;
        juce::StringArray notes;
        juce::StringArray missingAudio;     // archivos que el proyecto nombra y no están
        void note (const juce::String& text) { notes.addIfNotAlreadyThere (text); }
    };

    /** Identificador en este programa de un VST3 a partir de su clase (32 cifras). Vacío si no está instalado. */
    using FindPlugin = std::function<juce::String (const juce::String& classId, bool instrument)>;

    /** Lee un proyecto guardado (project.xml). */
    juce::String readProject (const juce::File& projectFolder, Song& song, Report& report);

    /**
        Escribe un proyecto nuevo. Los archivos de audio de la canción tienen que estar ya dentro de 'projectFolder'; las
        tomas estiradas se calculan aquí. Con keepGoing a false, devuelve «Cancelado.».
    */
    juce::String writeProject (Song& song, const juce::File& projectFolder, const FindPlugin& findPlugin, const KeepGoing& keepGoing, Report& report);

    /** Prepara la carpeta, llama a 'fill' para que la llene y deja el proyecto escrito. Si algo falla, no deja nada. */
    juce::String importSong (const juce::File& wantedFolder, const std::function<juce::String (const juce::File& audioFolder, Song&)>& fill,
                             const FindPlugin& findPlugin, const KeepGoing& keepGoing, Report& report, juce::File& projectFolder);

    /** Frecuencia, canales y duración de un archivo de audio. */
    struct AudioInfo { double sampleRate = 0.0, seconds = 0.0; int channels = 0; juce::int64 samples = 0; };
    std::optional<AudioInfo> audioInfo (const juce::File& file);
}
