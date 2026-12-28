// Pruebas de la biblioteca de la mesa de DJ: datos guardados, listas, importación de rekordbox y M3U, tonalidades y ondas.
#include "TestFramework.h"
#include "dj/DjKeys.h"
#include "dj/DjLibrary.h"
#include "dj/DjWave.h"

#include <cmath>
#include <numbers>

using namespace amt;

namespace
{
    struct Folder
    {
        Folder() : dir (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-biblioteca-dj").getNonexistentSibling()) { dir.createDirectory(); }
        ~Folder() { dir.deleteRecursively(); }
        juce::File song (const juce::String& name) const
        {
            const auto f = dir.getChildFile (name);
            f.create();
            f.replaceWithText ("audio " + name);
            return f;
        }
        juce::File dir;
    };
}

TEST_CASE ("Biblioteca de DJ: lo guardado se lee igual")
{
    const Folder folder;
    const auto song = folder.song ("tema.wav");
    dj::Library a;
    auto& r = a.touch (song);
    r.title = juce::String::fromUTF8 ("Canción & «título»");
    r.artist = "Artista";
    r.genre = "House";
    r.rating = 4;
    r.colour = 0xffe25a42;
    r.analysed = r.tagsRead = true;
    r.bpm = 124.02;
    r.beats = dj::straightGrid (0.35, 60.0 / 124.02, 200.0);
    r.camelot = "8A";
    r.cue = 1.5;
    r.hot[0] = { 0.0, "Intro", 0 };
    r.hot[7] = { 90.25, {}, 0xff00ff00 };
    r.loops[2] = { 10.0, 18.0, "Puente" };
    a.playlists.push_back ({ "Viernes", { song.getFullPathName() } });
    a.smartLists.push_back ({ "House rápido", { {}, "house", 120.0, 130.0, "9A", 3, 0, false } });
    a.prepare = { song.getFullPathName() };
    a.logPlay (song.getFullPathName(), 5000, 1000);
    const auto tracks = folder.dir.getChildFile ("t.xml"), lists = folder.dir.getChildFile ("l.xml");
    CHECK (a.saveTracks (tracks));
    CHECK (a.saveLists (lists));

    dj::Library b;
    b.loadTracks (tracks);
    b.loadLists (lists);
    const auto* s = b.find (song.getFullPathName());
    REQUIRE (s != nullptr);
    CHECK (s->title == r.title);
    CHECK (s->rating == 4);
    CHECK (s->colour == 0xffe25a42);
    CHECK (s->analysed && s->tagsRead);
    CHECK (s->beats.size() == r.beats.size());
    CHECK_NEAR (s->beats.back(), r.beats.back(), 1e-3);
    CHECK_NEAR (s->hot[0].at, 0.0, 1e-9);
    CHECK (s->hot[0].name == "Intro");
    CHECK (! s->hot[1].isSet());
    CHECK (s->hot[7].colour == 0xff00ff00);
    CHECK (s->loops[2].name == "Puente");
    CHECK (s->plays == 1);
    CHECK (b.playlists.size() == 1 && b.playlists[0].paths.size() == 1);
    CHECK (b.smartLists.size() == 1 && b.smartLists[0].rule == a.smartLists[0].rule);
    CHECK (b.prepare.size() == 1);
    CHECK (b.history.size() == 1 && b.history[0].plays.size() == 1 && b.history[0].plays[0].first == 5000);
    // La lista inteligente encuentra la canción; con otra tonalidad, no
    CHECK (b.smartTracks (b.smartLists[0].rule, 0).size() == 1);
    auto other = b.smartLists[0].rule;
    other.camelot = "3B";
    CHECK (b.smartTracks (other, 0).empty());
}

TEST_CASE ("Biblioteca de DJ: entiende el archivo de las versiones anteriores y detecta los cambios")
{
    const Folder folder;
    const auto song = folder.song ("viejo.wav");
    const auto xml = folder.dir.getChildFile ("dj-canciones.xml");
    xml.replaceWithText ("<DJTRACKS><TRACK path=\"" + song.getFullPathName() + "\" size=\"" + juce::String (song.getSize()) + "\" modified=\""
                         + juce::String (song.getLastModificationTime().toMilliseconds())
                         + "\" bpm=\"120\" lufs=\"-9.5\" key=\"La menor\" camelot=\"8A\" cue=\"2.0\" hot=\"1.0000 -1.0000 3.5000 -1.0000\" grid=\"0.5 0.5 100\"/></DJTRACKS>");
    dj::Library lib;
    lib.loadTracks (xml);
    auto& r = lib.touch (song);
    CHECK (r.analysed);
    CHECK (r.beats.size() == 100);
    CHECK_NEAR (r.hot[2].at, 3.5, 1e-9);
    CHECK (! r.hot[5].isSet());
    // El archivo cambia: hay que analizarlo otra vez, pero las memorias siguen
    song.appendText ("mas");
    auto& changed = lib.touch (song);
    CHECK (! changed.analysed);
    CHECK (changed.beats.empty());
    CHECK_NEAR (changed.hot[2].at, 3.5, 1e-9);
}

TEST_CASE ("Biblioteca de DJ: importa la colección de rekordbox")
{
    const Folder folder;
    const auto song = folder.song ("Mi tema + remix.wav");
    const auto location = "file://localhost" + juce::String (song.getFullPathName().startsWithChar ('/') ? "" : "/")
                          + song.getFullPathName().replaceCharacter ('\\', '/').replace (" ", "%20").replace ("+", "%2B");
    const auto xml = folder.dir.getChildFile ("rekordbox.xml");
    xml.replaceWithText ("<?xml version=\"1.0\" encoding=\"UTF-8\"?><DJ_PLAYLISTS Version=\"1.0.0\"><COLLECTION Entries=\"2\">"
                         "<TRACK TrackID=\"7\" Name=\"Mi tema\" Artist=\"Yo\" TotalTime=\"120\" AverageBpm=\"128.00\" Rating=\"204\" PlayCount=\"3\" Tonality=\"Am\" DateAdded=\"2024-05-01\" Location=\"" + location + "\">"
                         "<TEMPO Inizio=\"0.250\" Bpm=\"128.00\" Metro=\"4/4\" Battito=\"2\"/>"
                         "<POSITION_MARK Name=\"Drop\" Type=\"0\" Start=\"30.0\" Num=\"1\" Red=\"255\" Green=\"0\" Blue=\"16\"/>"
                         "<POSITION_MARK Name=\"\" Type=\"0\" Start=\"0.5\" Num=\"-1\"/>"
                         "<POSITION_MARK Name=\"Vuelta\" Type=\"4\" Start=\"60.0\" End=\"67.5\" Num=\"-1\"/></TRACK>"
                         "<TRACK TrackID=\"8\" Name=\"Falta\" Location=\"file://localhost/no/existe.mp3\"/></COLLECTION>"
                         "<PLAYLISTS><NODE Type=\"0\" Name=\"ROOT\"><NODE Type=\"0\" Name=\"Bodas\"><NODE Name=\"Baile\" Type=\"1\" KeyType=\"0\"><TRACK Key=\"7\"/><TRACK Key=\"8\"/></NODE></NODE></NODE></PLAYLISTS></DJ_PLAYLISTS>");
    dj::Library lib;
    const auto result = lib.importRekordbox (xml);
    CHECK (result.error.isEmpty());
    CHECK (result.tracks == 1);
    CHECK (result.missing == 1);
    CHECK (result.lists == 1);
    const auto* r = lib.find (song.getFullPathName());
    REQUIRE (r != nullptr);
    CHECK (r->title == "Mi tema");
    CHECK (r->rating == 4);
    CHECK (r->camelot == "8A");
    CHECK_NEAR (r->bpm, 128.0, 1e-9);
    // El primer pulso guardado es un «2»: el primero de compás de la rejilla cae un pulso antes o tres después
    REQUIRE (r->beats.size() > 200);
    const double period = 60.0 / 128.0;
    const double bars = (r->beats[0] - (0.25 - period)) / (4.0 * period);
    CHECK_NEAR (bars, std::round (bars), 1e-6);
    CHECK_NEAR (r->hot[1].at, 30.0, 1e-9);
    CHECK (r->hot[1].colour == 0xffff0010);
    CHECK_NEAR (r->cue, 0.5, 1e-9);
    CHECK (r->loops[0].isSet() && r->loops[0].name == "Vuelta");
    CHECK (lib.playlists.size() == 1);
    CHECK (lib.playlists[0].name == "Bodas / Baile");
    CHECK (lib.playlists[0].paths.size() == 1);
    CHECK (dj::Library().importRekordbox (song).error.isNotEmpty());
}

TEST_CASE ("Biblioteca de DJ: listas M3U de ida y vuelta")
{
    const Folder folder;
    const auto a = folder.song ("uno.wav");
    const auto b = folder.song (juce::String::fromUTF8 ("señal dos.wav"));
    dj::Library lib;
    lib.touch (a);
    const auto file = folder.dir.getChildFile ("Mi lista.m3u8");
    CHECK (lib.exportM3u (file, { a.getFullPathName(), b.getFullPathName() }));
    auto result = lib.importM3u (file);
    CHECK (result.tracks == 2);
    CHECK (lib.playlists.back().name == "Mi lista");
    CHECK (lib.playlists.back().paths[1] == b.getFullPathName());
    file.replaceWithText (juce::String::fromUTF8 ("#EXTM3U\nuno.wav\nno está.wav\n"));
    result = lib.importM3u (file);
    CHECK (result.tracks == 1 && result.missing == 1);
    CHECK (lib.playlists.back().name == "Mi lista 2");
}

TEST_CASE ("Tonalidades: Camelot desde cualquier notación")
{
    CHECK (dj::camelotFromText ("Am") == "8A");
    CHECK (dj::camelotFromText ("C") == "8B");
    CHECK (dj::camelotFromText ("F#m") == "11A");
    CHECK (dj::camelotFromText ("Gb") == "2B");
    CHECK (dj::camelotFromText ("Abm") == "1A");
    CHECK (dj::camelotFromText ("La menor") == "8A");
    CHECK (dj::camelotFromText ("Sol mayor") == "9B");
    CHECK (dj::camelotFromText ("12a") == "12A");
    CHECK (dj::camelotFromText ("1m") == "8A");
    CHECK (dj::camelotFromText ("1d") == "8B");
    CHECK (dj::camelotFromText ("").isEmpty());
    CHECK (dj::camelotFromText ("99A").isEmpty());
    CHECK (dj::shiftCamelot ("8A", 1) == "3A");
    CHECK (dj::camelotCompatible ("12A", "1A"));
    CHECK (! dj::camelotCompatible ("12A", "1B"));
}

TEST_CASE ("Onda en tres bandas: cada tono sale en la suya")
{
    constexpr double sr = 44100.0;
    juce::AudioBuffer<float> audio (2, static_cast<int> (sr * 3));
    const double hz[3] = { 60.0, 800.0, 8000.0 };
    for (int i = 0; i < audio.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c)
            audio.setSample (c, i, 0.5f * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz[static_cast<size_t> (i / sr)] * i / sr)));
    const auto wave = dj::computeBandWave (audio, sr);
    CHECK_NEAR (wave.seconds, 3.0, 1e-6);
    CHECK (wave.columns.size() == 450);
    for (size_t band = 0; band < 3; ++band)
    {
        const auto v = wave.between (static_cast<double> (band) + 0.4, static_cast<double> (band) + 0.6);
        for (size_t k = 0; k < 3; ++k)
            CHECK (k == band ? v[k] > 200 : v[k] < 120);
    }
    const auto mini = dj::miniWave (wave, 30);
    CHECK (mini.length() == 30);
    CHECK (dj::miniWaveColumn (mini, 4).second == 0);
    CHECK (dj::miniWaveColumn (mini, 14).second == 1);
    CHECK (dj::miniWaveColumn (mini, 25).second == 2);
    CHECK (wave.between (-5.0, -1.0)[0] == 0);
    CHECK (wave.between (100.0, 101.0)[0] == 0);
}
