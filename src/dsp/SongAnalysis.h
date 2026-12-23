#pragma once

#include "dsp/Harmony.h"
#include "dsp/TempoEstimator.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace amt::dsp
{
    /**
        Análisis completo de una canción (C++ puro, con tests): tempo y pulsos, compás,
        afinación, tonalidad, acordes y sonoridad (EBU R128).

        Pensado para un hilo de trabajo: 'progress' recibe 0..1 y devuelve false para cancelar.
    */
    struct SongAnalysis
    {
        bool valid = false;
        double duration = 0.0;                 // segundos
        double sampleRate = 0.0;

        // Ritmo
        double bpm = 0.0;                      // 0 = sin pulso claro
        double tempoConfidence = 0.0;          // 0..1
        std::vector<TempoEstimate> tempoCandidates;   // los que mejor encajan, de más a menos probable
        std::vector<double> beats;             // segundos; cubren toda la canción
        std::vector<double> beatAccent;        // fuerza de los inicios en cada pulso
        MeterEstimate meter;

        // Armonía
        double tuningCents = 0.0;              // La4 = 440 · 2^(cents/1200)
        KeyEstimate key;                       // con expectedKey, la que se pidió
        KeyEstimate heardKey;                  // la que sale de escuchar, sin tener en cuenta la pedida
        std::vector<ChordSpan> chords;
        ChordDetail detail = ChordDetail::full;
        std::vector<ChromaSegment> segments;   // uno por pulso (para rehacer los acordes)
        PitchClasses meanChroma {};
        Chromagram chromagram;                 // por trama (para rehacer los segmentos)
        std::vector<double> onset;             // envolvente de inicios
        double onsetFps = 0.0;

        // Sonoridad
        double integratedLufs = -100.0;
        double loudnessRangeLu = 0.0;
        double maxShortTermLufs = -100.0;
        double truePeakDb = -100.0;
        double samplePeakDb = -100.0;

        double referenceA4() const noexcept;
    };

    struct SongAnalysisOptions
    {
        ChordDetail detail = ChordDetail::full;
        double expectedBpm = 0.0;              // el tempo se busca solo cerca de este (±8 %); 0 = sin pista
        std::optional<Key> expectedKey;        // los acordes se buscan en esta tonalidad
    };

    SongAnalysis analyseSong (const float* const* channels, int numChannels, std::size_t length, double sampleRate,
                              const SongAnalysisOptions& options = {}, const std::function<bool (double)>& progress = {});

    /** Rehace acordes, tonalidad y compás con otro nivel de detalle (sin volver a escuchar el audio). */
    void reanalyseChords (SongAnalysis& analysis, ChordDetail detail);

    /**
        Cambia la rejilla de pulsos (factor 2 o 0.5, como rescaleBeats) y vuelve a calcular
        los acordes sobre la rejilla nueva, el tempo y el compás.
    */
    void rescaleTempo (SongAnalysis& analysis, double factor);
}
