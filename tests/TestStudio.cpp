#include "TestFramework.h"
#include "studio/Timeline.h"

#include <cmath>
#include <vector>

using namespace amt::studio;

TEST_CASE ("Estudio: tomas solapadas, la mas reciente tapa a la anterior")
{
    // Toma 1: 0..1000. Toma 2 encima: 300..600. Toma 3: 900..1200.
    const auto segs = resolveOverlaps ({ { 1, 0, 1000 }, { 2, 300, 300 }, { 3, 900, 300 } });
    const std::vector<Segment> expected {
        { 1, 0, 300, 0, 0 },
        { 2, 300, 300, 0, 1 },
        { 1, 600, 300, 600, 0 },
        { 3, 900, 300, 0, 2 },
    };
    CHECK (segs == expected);

    // Con recorte: la toma 2 empieza a leer en la muestra 50 de su audio
    const auto trimmed = resolveOverlaps ({ { 1, 0, 1000 }, { 2, 300, 300, 50 } });
    CHECK (trimmed.size() == 3 && trimmed[1].sourceOffset == 50 && trimmed[2].sourceOffset == 600);

    // Una toma que tapa por completo a otra la elimina
    const auto covered = resolveOverlaps ({ { 1, 100, 100 }, { 2, 0, 500 } });
    CHECK (covered.size() == 1);
    CHECK (covered[0].clipId == 2);

    // Longitud nula ignorada
    CHECK (resolveOverlaps ({ { 1, 0, 0 } }).empty());
}

TEST_CASE ("Estudio: compases, tiempos y formato")
{
    const double sr = 48000.0;   // 120 bpm -> 24000 muestras por tiempo
    CHECK_NEAR (samplesPerBeat (sr, 120.0), 24000.0, 1e-9);

    auto bb = positionToBarBeat (0, sr, 120.0, 4);
    CHECK (bb.bar == 1 && bb.beat == 1);
    bb = positionToBarBeat (24000 * 5, sr, 120.0, 4);
    CHECK (bb.bar == 2 && bb.beat == 2);
    bb = positionToBarBeat (-1, sr, 120.0, 4);     // cuenta previa
    CHECK (bb.bar == 0 && bb.beat == 4);
    bb = positionToBarBeat (-24000 * 4, sr, 120.0, 4);
    CHECK (bb.bar == 0 && bb.beat == 1);

    CHECK (barStart (24000 * 6 + 10, sr, 120.0, 4) == 24000 * 4);
    CHECK (formatTime (0, sr) == "0:00.0");
    CHECK (formatTime (static_cast<std::int64_t> (sr * 75.25), sr) == "1:15.2");
    CHECK (formatTime (-static_cast<std::int64_t> (sr * 2), sr) == "-0:02.0");
}

TEST_CASE ("Estudio: tiempos del metronomo dentro de cada bloque")
{
    const double sr = 48000.0;
    // Bloques de 512 desde la cuenta previa (-2 compases de 3/4 a 100 bpm) hasta 3 s
    const double spb = samplesPerBeat (sr, 100.0);
    std::int64_t pos = -static_cast<std::int64_t> (spb * 6.0);
    std::vector<std::int64_t> absolute;
    std::vector<bool> accents;
    while (pos < static_cast<std::int64_t> (sr * 3))
    {
        forEachBeat (pos, 512, sr, 100.0, 3, [&] (int offset, bool bar)
        {
            if (pos + offset < static_cast<std::int64_t> (sr * 3))
            {
                absolute.push_back (pos + offset);
                accents.push_back (bar);
            }
        });
        pos += 512;
    }

    // Tiempos esperados: de -6 a 4 (3 s = 5 tiempos a 100 bpm, el 5 cae en 3,0 s justos -> fuera)
    CHECK (absolute.size() == 11);
    for (size_t i = 0; i < absolute.size(); ++i)
    {
        const auto beat = static_cast<std::int64_t> (i) - 6;
        CHECK (absolute[i] == static_cast<std::int64_t> (std::floor (static_cast<double> (beat) * spb + 0.5)));
        CHECK (accents[i] == (((beat % 3) + 3) % 3 == 0));
    }
}

TEST_CASE ("Estudio: compensacion de latencia")
{
    auto t = compensateLatency (10000, 480);
    CHECK (t.start == 9520 && t.skipSamples == 0);
    t = compensateLatency (100, 480);
    CHECK (t.start == 0 && t.skipSamples == 380);
    t = compensateLatency (100, -5);
    CHECK (t.start == 100 && t.skipSamples == 0);
}

#include "library/ContentCatalog.h"
#include <set>

using namespace amt::library;

TEST_CASE ("Catalogo: entradas coherentes")
{
    std::set<std::string> ids;
    int recommended = 0;
    for (const auto& item : contentCatalog())
    {
        CHECK (ids.insert (item.id).second);
        CHECK (item.url.rfind ("https://", 0) == 0);
        CHECK (item.use != LicenseUse::unknown);
        CHECK (! item.license.empty() && ! item.author.empty() && ! item.homepage.empty());
        CHECK (item.approxBytes > 0);
        if (item.kind == ContentKind::sampleRepository)
        {
            CHECK (item.commit.size() == 40);
            CHECK (item.url.find (item.commit) != std::string::npos);
        }
        else
        {
            CHECK (item.sha256.size() == 64);
        }
        if (item.kind == ContentKind::soundFontFile)
            CHECK (! item.fileName.empty());
        if (item.recommended)
            ++recommended;
        CHECK (findContent (item.id) == &item);
    }
    CHECK (recommended >= 5);
    CHECK (findContent ("nada") == nullptr);
}

TEST_CASE ("Catalogo: comentario del zip y rutas seguras")
{
    // Zip vacío con comentario "abc"
    std::vector<std::uint8_t> data (100, 0x50);
    const std::uint8_t eocd[22] = { 0x50, 0x4b, 0x05, 0x06, 0,0, 0,0, 0,0, 0,0, 0,0,0,0, 0,0,0,0, 3, 0 };
    data.insert (data.end(), eocd, eocd + 22);
    data.push_back ('a'); data.push_back ('b'); data.push_back ('c');
    auto comment = zipCommentFromTail (data.data(), data.size());
    CHECK (comment.has_value() && *comment == "abc");
    data.push_back ('x');   // longitud ya no cuadra
    CHECK (! zipCommentFromTail (data.data(), data.size()).has_value());

    CHECK (safeRelativePath ("Repo-123/Data/a.wav", true) == "Data/a.wav");
    CHECK (safeRelativePath ("Repo-123/", true).empty());
    CHECK (safeRelativePath ("Repo/../../x", true).empty());
    CHECK (safeRelativePath ("/etc/passwd", false).empty());
    CHECK (safeRelativePath ("C:/x", false).empty());
    CHECK (safeRelativePath ("a\\b\\.\\c.txt", false) == "a/b/c.txt");

    const auto* dexed = findContent ("dexed");
    CHECK (dexed != nullptr);
    CHECK (archiveTargetPath (*dexed, "Dexed.vst3/Contents/x86_64-win/Dexed.vst3") == "Dexed.vst3/Contents/x86_64-win/Dexed.vst3");
    CHECK (archiveTargetPath (*dexed, "Dexed.exe").empty());
    CHECK (archiveTargetPath (*dexed, "carpeta/Otro.vst3/a") == "Otro.vst3/a");

    const auto* piano = findContent ("splendid-grand-piano");
    CHECK (archiveTargetPath (*piano, "SplendidGrandPiano-1c5/Splendid Grand Piano.sfz") == "Splendid Grand Piano.sfz");

    CHECK (formatBytes (73ull * 1024 * 1024) == "73 MB");
    CHECK (formatBytes (1200ull * 1024 * 1024) == "1,2 GB");
    CHECK (attributionText (*piano).find ("Splendid") != std::string::npos);
}

TEST_CASE ("Catalogo: direcciones de descarga permitidas")
{
    using namespace amt::library;
    CHECK (isAllowedDownloadUrl ("https://codeload.github.com/a/b/zip/0123"));
    CHECK (isAllowedDownloadUrl ("http://127.0.0.1:8765/repo.zip"));
    CHECK (isAllowedDownloadUrl ("http://localhost/x.zip"));
    CHECK (! isAllowedDownloadUrl ("http://example.com/x.zip"));
    CHECK (! isAllowedDownloadUrl ("http://127.0.0.1.evil.com/x.zip"));
    CHECK (! isAllowedDownloadUrl ("http://localhost.evil.com/x.zip"));
    CHECK (! isAllowedDownloadUrl ("ftp://127.0.0.1/x"));
    CHECK (! isAllowedDownloadUrl ("http://localhost:80@evil.com/x.zip"));
    CHECK (! isAllowedDownloadUrl ("http://127.0.0.1@evil.com/x.zip"));
    CHECK (! isAllowedDownloadUrl ("http://127.0.0.1:/x.zip"));
    CHECK (! isAllowedDownloadUrl ("https://"));
    CHECK (! isAllowedDownloadUrl (""));
}

TEST_CASE ("Catalogo: busqueda en Internet, validaciones")
{
    CHECK (isValidRepositoryName ("sfzinstruments/SplendidGrandPiano"));
    CHECK (isValidRepositoryName ("a-b_c/d.e"));
    CHECK (! isValidRepositoryName ("a/b/c"));
    CHECK (! isValidRepositoryName ("../b"));
    CHECK (! isValidRepositoryName ("a/.."));
    CHECK (! isValidRepositoryName ("a b/c"));
    CHECK (! isValidRepositoryName ("a/b?x=1"));
    CHECK (! isValidRepositoryName ("/b"));

    CHECK (isCommitHash ("1c595d827b7fd7f0be3134aaed0f90b3662a09cf"));
    CHECK (! isCommitHash ("1C595D827B7FD7F0BE3134AAED0F90B3662A09CF"));
    CHECK (! isCommitHash ("1c595d8"));

    CHECK (makeContentId ("Mi Piano/Bösendorfer 290!") == "mi-piano-b-sendorfer-290");
    CHECK (makeContentId ("---") == "contenido");
    CHECK (makeContentId (std::string (100, 'a')).size() == 60);

    CHECK (licenseUseForSpdx ("CC0-1.0") == LicenseUse::free);
    CHECK (licenseUseForSpdx ("mit") == LicenseUse::free);
    CHECK (licenseUseForSpdx ("CC-BY-4.0") == LicenseUse::attribution);
    CHECK (licenseUseForSpdx ("CC-BY-SA-4.0") == LicenseUse::conditions);
    CHECK (licenseUseForSpdx ("CC-BY-NC-SA-3.0") == LicenseUse::conditions);
    CHECK (licenseUseForSpdx ("GPL-3.0") == LicenseUse::conditions);
    CHECK (licenseUseForSpdx ("NOASSERTION") == LicenseUse::unknown);
    CHECK (licenseUseForSpdx ("") == LicenseUse::unknown);

    for (const auto& item : contentCatalog())
        if (item.kind == ContentKind::sampleRepository)
        {
            CHECK (isValidRepositoryName (item.repository));
            CHECK (item.url == codeloadZipUrl (item.repository, item.commit));
        }
}

TEST_CASE ("Estudio: dividir, recortar, fundidos y ganancia de tomas")
{
    const PlacedClip clip { 7, 1000, 0, 5000, 400, 600, -3.0f };

    PlacedClip left, right;
    CHECK (splitClip (clip, 3000, left, right));
    CHECK (left.start == 1000 && left.length == 2000 && left.offset == 0 && left.fadeIn == 400 && left.fadeOut == 0);
    CHECK (right.start == 3000 && right.length == 3000 && right.offset == 2000 && right.fadeIn == 0 && right.fadeOut == 600);
    CHECK (left.gainDb == -3.0f && right.gainDb == -3.0f);
    CHECK (! splitClip (clip, 1010, left, right));   // trozo demasiado corto
    CHECK (! splitClip (clip, 9000, left, right));   // fuera

    // Recortar el principio y recuperarlo (no se puede ir antes del principio del audio)
    const auto shorter = trimStart (clip, 2000);
    CHECK (shorter.start == 2000 && shorter.offset == 1000 && shorter.length == 4000 && shorter.end() == clip.end());
    const auto restored = trimStart (shorter, 0);
    CHECK (restored.start == 1000 && restored.offset == 0 && restored.length == 5000);
    CHECK (trimStart (clip, 7000).length == minClipLength);

    // Recortar el final y alargarlo hasta lo que hay grabado (8000 muestras)
    CHECK (trimEnd (clip, 4000, 8000).length == 3000);
    CHECK (trimEnd (clip, 20000, 8000).length == 8000);
    CHECK (trimEnd (right, 20000, 8000).end() == 3000 + 6000);   // desde su offset 2000 quedan 6000

    // Fundidos: no pasan de la longitud
    PlacedClip big = clip;
    big.fadeIn = 4000;
    big.fadeOut = 4000;
    big = clampFades (big);
    CHECK (big.fadeIn + big.fadeOut == big.length && big.fadeIn == 2500);

    // Ganancia con fundidos: 0 al principio y al final, -3 dB en medio, potencia constante a medio fundido
    CHECK_NEAR (clipGainAt (clip, 0), 0.0, 1e-6);
    CHECK_NEAR (clipGainAt (clip, 2500), std::pow (10.0, -3.0 / 20.0), 1e-5);
    CHECK_NEAR (clipGainAt (clip, 5000), 0.0, 1e-6);
    CHECK_NEAR (clipGainAt (clip, 200), std::pow (10.0, -3.0 / 20.0) * std::sin (3.14159265358979 / 4.0), 1e-4);
}

TEST_CASE ("Estudio: elegir toma por tramos (comping)")
{
    // Tres pasadas de la misma frase (0..10000); suena la última
    std::vector<PlacedClip> takes { { 1, 0, 0, 10000 }, { 2, 0, 0, 10000 }, { 3, 0, 0, 10000 } };
    CHECK (clipsAt (takes, 5000) == std::vector<int> ({ 2, 1, 0 }));
    CHECK (clipsAt (takes, 10000).empty());

    // De 2000 a 4000, la primera pasada
    CHECK (promoteRange (takes, 0, 2000, 4000));
    CHECK (takes.size() == 4 && takes.back().clipId == 1 && takes.back().offset == 2000 && takes.back().length == 2000);
    CHECK (takes.back().fadeIn > 0 && takes.back().fadeOut > 0);   // cortes sin chasquidos
    const auto segs = resolveOverlaps (placementsOf (takes));
    CHECK (segs.size() == 3);
    CHECK (segs[0].clipId == 3 && segs[1].clipId == 1 && segs[1].start == 2000 && segs[1].sourceOffset == 2000 && segs[2].clipId == 3);

    // La toma entera: se sube sin copiarla
    std::vector<PlacedClip> two { { 1, 0, 0, 1000 }, { 2, 0, 0, 1000 } };
    CHECK (promoteRange (two, 0, 0, 5000));
    CHECK (two.size() == 2 && two.back().clipId == 1);
    CHECK (! promoteRange (two, 0, 2000, 3000));   // fuera de la toma
    CHECK (! promoteRange (two, 5, 0, 100));
}

TEST_CASE ("Estudio: fundidos cruzados al grabar encima (pinchar) en vez de cortes secos")
{
    using namespace amt::studio;
    // Toma 1 de 0 a 10000; la 2 la tapa de 4000 a 6000 (grabada encima)
    const std::vector<ClipPlacement> placements { { 1, 0, 10000, 0 }, { 2, 4000, 2000, 0 } };
    const auto segs = crossfadeOverlaps (resolveOverlaps (placements), placements, 480);
    REQUIRE (segs.size() == 3);
    // La de debajo sigue sonando 480 muestras dentro de la nueva mientras se apaga
    CHECK (segs[0].start == 0 && segs[0].length == 4480 && segs[0].fadeOut == 480 && segs[0].fadeIn == 0);
    CHECK (segs[1].clipId == 2 && segs[1].start == 4000 && segs[1].fadeIn == 480 && segs[1].fadeOut == 480);
    // Y vuelve a entrar antes de que la nueva termine, desde su mismo sitio del audio
    CHECK (segs[2].start == 5520 && segs[2].length == 4480 && segs[2].sourceOffset == 5520 && segs[2].fadeIn == 480);

    // Potencia constante en el cruce: seno² + coseno² = 1
    for (std::int64_t k = 0; k < 480; k += 37)
    {
        const float in = crossfadeGain (segs[1], k);
        const float out = crossfadeGain (segs[0], 4000 + k);
        CHECK (std::abs (in * in + out * out - 1.0f) < 1.0e-4f);
    }
    CHECK (crossfadeGain (segs[0], 100) == 1.0f);
}

TEST_CASE ("Estudio: sin cruce donde no hay audio para alargar ni entre trozos que se tocan sin taparse")
{
    using namespace amt::studio;
    // La toma de debajo termina justo donde empieza la nueva: no hay que cruzar nada
    const std::vector<ClipPlacement> side { { 1, 0, 1000, 0 }, { 2, 1000, 1000, 0 } };
    const auto a = crossfadeOverlaps (resolveOverlaps (side), side, 480);
    REQUIRE (a.size() == 2);
    CHECK (a[0].fadeOut == 0 && a[1].fadeIn == 0 && a[0].length == 1000);

    // Toma encima muy corta: el cruce se limita a la mitad de su longitud
    const std::vector<ClipPlacement> shortTake { { 1, 0, 10000, 0 }, { 2, 5000, 200, 0 } };
    const auto b = crossfadeOverlaps (resolveOverlaps (shortTake), shortTake, 480);
    REQUIRE (b.size() == 3);
    CHECK (b[1].fadeIn == 100 && b[1].fadeOut == 100);
}
