#pragma once

#include "compose/Composer.h"
#include "theory/MusicTheory.h"

#include <optional>
#include <string>
#include <vector>

namespace amt::compose
{
    /**
        Revisión musical de una canción escrita (C++ puro, con tests): lo que se ve en las notas sin oírla. No dice si
        algo está mal —un choque puede ser a propósito—: señala dónde mirar.
    */
    struct CheckTrack
    {
        std::string name;
        bool drums = false;
        std::vector<Note> notes;             // pulsos desde el principio de la canción, ordenadas
    };

    struct CheckSection
    {
        std::string name;
        int bar = 1, bars = 1;
        std::optional<double> energy;        // 0..10
    };

    struct CheckOptions
    {
        std::vector<double> barStarts;       // pulso en el que empieza cada compás, y el final del último
        int firstBar = 1;                    // número del primero
        std::optional<theory::Key> key;
        std::vector<CheckSection> sections;
        int maxPerKind = 25;
    };

    struct Finding
    {
        enum class Kind { clash, outOfKey, repetition, gap, lowRegister, mechanical, flatDynamics };
        Kind kind;
        int bar = 0, bars = 0;               // dónde (0: en toda la canción)
        double beat = 0.0;                   // desde 1 (0: sin precisar)
        std::vector<int> tracks;             // posiciones en la lista
        std::vector<int> pitches;
        double amount = 0.0;                 // según lo que sea: pulsos que dura, veces que se repite, notas...
        std::string section, other;          // en flatDynamics, la que debería crecer y con cuál se compara
    };

    struct TrackSummary
    {
        int notes = 0, lowest = 0, highest = 0, median = 0;
        double notesPerBar = 0.0, velocityMean = 0.0, velocitySpread = 0.0;
        int distinctBars = 0, usedBars = 0;  // compases diferentes entre los que tienen notas
    };

    struct SongReport
    {
        std::vector<Finding> findings;
        std::vector<TrackSummary> tracks;
        std::vector<double> sectionDensity;  // notas por compás de todas las pistas, por sección
        std::vector<double> sectionVelocity;
        int omitted = 0;                     // hallazgos que no caben
    };

    const char* findingKey (Finding::Kind kind) noexcept;
    SongReport checkSong (const std::vector<CheckTrack>& tracks, const CheckOptions& options);
}
