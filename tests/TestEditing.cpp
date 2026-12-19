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
