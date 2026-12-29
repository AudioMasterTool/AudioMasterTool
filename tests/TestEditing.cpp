#include "TestFramework.h"
#include "studio/Timeline.h"

#include <vector>

using namespace amt::studio;

namespace
{
    PlacedClip clip (int id, std::int64_t start, std::int64_t length, std::int64_t offset = 0)
    {
        PlacedClip c;
        c.clipId = id;
        c.start = start;
        c.length = length;
        c.offset = offset;
        return c;
    }

    /** Qué toma y qué muestra de su audio suena en una posición (-1 si nada). */
    std::pair<int, std::int64_t> soundAt (const std::vector<PlacedClip>& clips, std::int64_t pos)
    {
        for (const auto& s : resolveOverlaps (placementsOf (clips)))
            if (pos >= s.start && pos < s.start + s.length)
                return { s.clipId, s.sourceOffset + (pos - s.start) };
        return { -1, -1 };
    }
}

TEST_CASE ("Edición: copiar un tramo coge lo que suena, con fundidos cortos en los cortes")
{
    // Toma 1 de 0 a 10000; toma 2 encima de 4000 a 6000
    std::vector<PlacedClip> track { clip (1, 0, 10000), clip (2, 4000, 2000, 500) };
    const auto pieces = extractRange (track, 3000, 7000, 32);
    CHECK (pieces.size() == 3);
    std::int64_t total = 0;
    for (const auto& p : pieces)
        total += p.length;
    CHECK (total == 4000);
    // Pegadas en 20000 suenan igual que el original en 3000..7000
    auto copy = track;
    pasteClips (copy, pieces, 20000, 4000, 32);
    bool same = true;
    for (std::int64_t t = 3000; t < 7000; t += 97)
        same = same && soundAt (copy, 20000 + t - 3000) == soundAt (track, t);
    CHECK (same);
    // Fundidos: solo en los dos bordes del tramo
    for (const auto& p : pieces)
    {
        if (p.start == 0) CHECK (p.fadeIn == 32);
        else CHECK (p.fadeIn == 0);
        if (p.start + p.length == 4000) CHECK (p.fadeOut == 32);
        else CHECK (p.fadeOut == 0);
    }
    CHECK (extractRange (track, 12000, 15000, 32).empty());
}

TEST_CASE ("Edición: borrar, pegar encima, quitar e insertar tiempo")
{
    std::vector<PlacedClip> track { clip (1, 1000, 9000) };
    eraseRange (track, 4000, 5000, 16);
    CHECK (track.size() == 2);
    CHECK (soundAt (track, 4500).first == -1);
    CHECK (soundAt (track, 3999) == (std::pair<int, std::int64_t> { 1, 2999 }));
    CHECK (soundAt (track, 5000) == (std::pair<int, std::int64_t> { 1, 4000 }));
    CHECK (track[0].fadeOut == 16 && track[1].fadeIn == 16);

    // Pegar encima sustituye (no deja tomas debajo)
    std::vector<PlacedClip> t2 { clip (1, 0, 10000) };
    pasteClips (t2, { clip (7, 0, 2000) }, 3000, 2000, 0);
    CHECK (soundAt (t2, 3500).first == 7);
    CHECK (clipsAt (t2, 3500).size() == 1);
    CHECK (soundAt (t2, 5000) == (std::pair<int, std::int64_t> { 1, 5000 }));

    // Quitar tiempo: lo de después se adelanta
    std::vector<PlacedClip> t3 { clip (1, 0, 4000), clip (2, 6000, 2000) };
    removeTime (t3, 2000, 3000, 0);
    CHECK (soundAt (t3, 1999) == (std::pair<int, std::int64_t> { 1, 1999 }));
    CHECK (soundAt (t3, 2000) == (std::pair<int, std::int64_t> { 1, 3000 }));
    CHECK (soundAt (t3, 5000) == (std::pair<int, std::int64_t> { 2, 0 }));

    // Insertar tiempo: lo de después se retrasa y la toma cortada se parte
    std::vector<PlacedClip> t4 { clip (1, 0, 4000), clip (2, 6000, 2000) };
    insertTime (t4, 2000, 1500, 8);
    CHECK (soundAt (t4, 2500).first == -1);
    CHECK (soundAt (t4, 3500) == (std::pair<int, std::int64_t> { 1, 2000 }));
    CHECK (soundAt (t4, 7500) == (std::pair<int, std::int64_t> { 2, 0 }));

    // Trozos que quedarían diminutos se descartan
    std::vector<PlacedClip> t5 { clip (1, 0, 1000) };
    eraseRange (t5, 10, 990, 0);
    CHECK (t5.empty());
}

TEST_CASE ("Ripple: los tramos se juntan y lo de después se mueve")
{
    CHECK ((mergeSpans ({ { 50, 80 }, { 10, 20 }, { 20, 30 }, { 60, 90 }, { 5, 5 } }) == std::vector<TimeSpan> { { 10, 30 }, { 50, 90 } }));
    std::vector<PlacedClip> clips { { 1, 0, 0, 1000 }, { 2, 1000, 0, 500 }, { 3, 2000, 0, 500 } };
    clips[2].uid = 7;
    shiftClipsAfter (clips, 1000, -400, { 7 });
    CHECK (clips[0].start == 0 && clips[1].start == 600 && clips[2].start == 2000);
    shiftClipsAfter (clips, 500, -5000);
    CHECK (clips[1].start == 0 && clips[2].start == 0);            // nunca antes del principio
}

TEST_CASE ("Carriles: se reparten sin pisarse y en orden")
{
    const auto lanes = splitIntoLanes ({ { 1, 0, 0, 1000 }, { 2, 500, 0, 1000 }, { 3, 1000, 0, 500 }, { 4, 0, 0, 2000 } });
    REQUIRE (lanes.size() == 3);
    CHECK (lanes[0].size() == 2 && lanes[0][1].clipId == 3);
    CHECK (lanes[1].size() == 1 && lanes[1][0].clipId == 2);
    CHECK (lanes[2].size() == 1 && lanes[2][0].clipId == 4);
}

TEST_CASE ("Carriles: elegir un trozo de cada toma, cruzados, y sin amontonar lo tapado")
{
    const std::vector<PlacedClip> takes { { 1, 0, 0, 10000 }, { 2, 0, 0, 10000 }, { 3, 0, 0, 10000 } };
    const auto lanes = splitIntoLanes (takes);
    REQUIRE (lanes.size() == 3);
    auto clips = takes;                                             // suena la 3
    const auto sounding = [&clips] (std::int64_t at)
    {
        for (const auto& s : resolveOverlaps (placementsOf (clips)))
            if (at >= s.start && at < s.start + s.length)
                return s.clipId;
        return 0;
    };
    REQUIRE (useLane (clips, lanes, 0, 2000, 5000, 480));
    REQUIRE (useLane (clips, lanes, 1, 5000, 8000, 480));
    CHECK (sounding (100) == 3 && sounding (2500) == 1 && sounding (4999) == 1 && sounding (5000) == 2 && sounding (9000) == 3);
    // La 1 sigue 480 muestras por debajo de la 2: hay con qué cruzarse, sin caer a silencio
    const auto faded = crossfadeOverlaps (resolveOverlaps (placementsOf (clips)), placementsOf (clips), 480);
    bool crossed = false;
    for (const auto& s : faded)
        if (s.clipId == 1)
            crossed = s.start + s.length == 5480 && s.fadeOut == 480;
    CHECK (crossed);
    for (const auto& c : clips)
        if (c.clipId != 3)
            CHECK (c.fadeIn == 0 && c.fadeOut == 0);

    // Volver a elegir encima muchas veces no amontona tomas
    for (int i = 0; i < 20; ++i)
        CHECK (useLane (clips, lanes, static_cast<std::size_t> (i % 3), 0, 10000, 480));
    CHECK (clips.size() == 1 && clips[0].clipId == 2);

    // Fuera de la toma, nada; y un trozo suelto entra y sale con un fundido corto
    std::vector<PlacedClip> empty;
    CHECK (! useLane (empty, lanes, 0, 20000, 30000, 480));
    CHECK (useLane (empty, lanes, 0, 1000, 3000, 480));
    REQUIRE (empty.size() == 1);
    CHECK (empty[0].start == 1000 && empty[0].offset == 1000 && empty[0].length == 2000 && empty[0].fadeIn == 240 && empty[0].fadeOut == 240);
}
