#pragma once

#include "dsp/Transients.h"
#include "studio/TempoMap.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <cstdint>
#include <functional>
#include <vector>

/**
    Audio elástico: marcas sobre una toma que se mueven en el tiempo; lo de en medio se estira o se encoge sin cambiar de
    tono. Cuantizar es llevar las marcas a la rejilla. Las posiciones son muestras desde donde empieza a sonar la toma.
*/
namespace amt::studio
{
    struct WarpMarker
    {
        std::int64_t source = 0;            // dónde está en lo grabado
        std::int64_t target = 0;            // dónde tiene que sonar
        bool moved() const noexcept { return source != target; }
        bool operator== (const WarpMarker&) const = default;
    };

    /** Lo más que se estira o se encoge un trozo entre dos marcas. */
    constexpr double maxWarp = 4.0;

    /** Ordenadas, sin cruzarse ni pasarse de maxWarp, y con el principio y el final fijos. */
    std::vector<WarpMarker> tidyMarkers (std::vector<WarpMarker> markers, std::int64_t length);
    /** Mueve una marca hasta donde dejan sus vecinas. */
    void moveMarker (std::vector<WarpMarker>& markers, std::size_t index, std::int64_t target, std::int64_t length);

    struct QuantizeGrid
    {
        double beats = 0.25;                // cada cuántos pulsos hay una línea (0,25 = semicorchea)
        double strength = 1.0;              // 0..1: cuánto se acerca cada golpe
        double swing = 0.0;                 // 0..1: retraso de las líneas pares (1 = tresillo)
        double keepWithin = 0.0;            // pulsos: lo que se aparte menos de esto se queda como se tocó
    };
    /**
        Marcas en los golpes con su sitio en la rejilla. 'start' es la muestra de la canción donde empieza a sonar la
        toma. Si dos golpes van a la misma línea, manda el más fuerte y el otro se mueve con él.
    */
    std::vector<WarpMarker> quantizeTransients (const std::vector<dsp::Transient>& hits, const TempoMap& map, double sampleRate, std::int64_t start,
                                                std::int64_t length, const QuantizeGrid& grid);

    /** Muestra de lo grabado que suena en 'target'. */
    double warpedSource (const std::vector<WarpMarker>& markers, std::int64_t length, double target) noexcept;

    /**
        El audio con las marcas en su sitio (el mismo largo). Con 'keepAttacks', los primeros milisegundos de cada marca son
        los originales, sin estirar: así los golpes no pierden pegada. Bloquea.
    */
    juce::AudioBuffer<float> renderWarp (const juce::AudioBuffer<float>& audio, double sampleRate, const std::vector<WarpMarker>& markers, bool keepAttacks);
}
