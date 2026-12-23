#include "TestFramework.h"
#include "compose/SongCheck.h"

#include <algorithm>

using namespace amt::compose;

namespace
{
    CheckOptions fourFour (int bars)
    {
        CheckOptions o;
        for (int b = 0; b <= bars; ++b)
            o.barStarts.push_back (b * 4.0);
        return o;
    }

    Note note (double start, double length, int pitch, int velocity = 90)
    {
        Note n;
        n.start = start;
        n.length = length;
        n.pitch = pitch;
        n.velocity = velocity;
        return n;
    }

    int count (const SongReport& r, Finding::Kind kind)
    {
        return static_cast<int> (std::count_if (r.findings.begin(), r.findings.end(), [kind] (const Finding& f) { return f.kind == kind; }));
    }
}

TEST_CASE ("Revisar la canción: choques de semitono que duran, no los de paso ni los de batería")
{
    CheckTrack melody { "Voz", false, { note (0, 2, 64), note (4, 0.25, 65) } };
    CheckTrack chords { "Piano", false, { note (0, 4, 65), note (4, 4, 64) } };
    CheckTrack drums { "Batería", true, { note (0, 4, 63) } };
    const auto r = checkSong ({ melody, chords, drums }, fourFour (2));
    CHECK (count (r, Finding::Kind::clash) == 1);
    CHECK (r.findings[0].bar == 1);
    CHECK_NEAR (r.findings[0].amount, 2.0, 1e-9);
    CHECK (r.findings[0].tracks == std::vector<int> ({ 0, 1 }));
}

TEST_CASE ("Revisar la canción: fuera de la tonalidad, huecos y graves que se pisan")
{
    auto options = fourFour (6);
    options.firstBar = 5;
    options.key = amt::theory::Key { 9, true };          // La menor
    CheckTrack bass { "Bajo", false, { note (0, 4, 33), note (4, 4, 33), note (8, 4, 33) } };
    CheckTrack low { "Piano", false, { note (0, 4, 40), note (4, 4, 40), note (8, 4, 68), note (20, 4, 61) } };   // Sol# vale (sensible); Do# no
    const auto r = checkSong ({ bass, low }, options);
    CHECK (count (r, Finding::Kind::outOfKey) == 1);
    CHECK (count (r, Finding::Kind::lowRegister) == 1);
    CHECK (count (r, Finding::Kind::gap) == 1);
    for (const auto& f : r.findings)
    {
        if (f.kind == Finding::Kind::outOfKey) CHECK (f.bar == 10 && f.pitches[0] == 61);
        if (f.kind == Finding::Kind::lowRegister) CHECK (f.bar == 5 && f.bars == 2);
        if (f.kind == Finding::Kind::gap) CHECK (f.bar == 8 && f.bars == 2);
    }
}

TEST_CASE ("Revisar la canción: repeticiones aunque estén humanizadas, y secciones que no crecen")
{
    CheckTrack loop { "Bajo", false, {} };
    for (int bar = 0; bar < 16; ++bar)
        for (int beat = 0; beat < 4; ++beat)
            loop.notes.push_back (note (bar * 4 + beat + (bar % 3) * 0.01, 0.5, bar % 2 ? 40 : 45, 80 + bar % 5));
    auto options = fourFour (16);
    options.sections = { { "Estrofa", 1, 8, 4.0 }, { "Estribillo", 9, 8, 9.0 } };
    const auto r = checkSong ({ loop }, options);
    CHECK (count (r, Finding::Kind::repetition) == 1);
    CHECK (count (r, Finding::Kind::flatDynamics) == 1);
    CHECK (r.tracks[0].distinctBars == 2 && r.tracks[0].usedBars == 16);
    CHECK_NEAR (r.sectionDensity[0], 4.0, 1e-9);
}

TEST_CASE ("Revisar la canción: nada escrito no rompe nada, y el límite avisa de lo que falta")
{
    CHECK (checkSong ({}, {}).findings.empty());
    CheckTrack a { "A", false, {} }, b { "B", false, {} };
    for (int bar = 0; bar < 10; ++bar)
    {
        a.notes.push_back (note (bar * 4, 1.0 + bar * 0.2, 60 + bar));
        b.notes.push_back (note (bar * 4, 4, 61 + bar));
    }
    auto options = fourFour (10);
    options.maxPerKind = 3;
    const auto r = checkSong ({ a, b }, options);
    CHECK (count (r, Finding::Kind::clash) == 3);
    CHECK (r.omitted == 7);
}
