// Música con IA: catálogo fijado, descarga e instalación, petición al motor (uno de mentira) y tomas en el proyecto.
#include "TestFramework.h"
#include "generation/MusicGenerator.h"
#include "library/ContentCatalog.h"

#include <juce_cryptography/juce_cryptography.h>

#include <cmath>
#include <set>

using namespace amt;
using namespace amt::generation;

namespace
{
    struct TempFolder
    {
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("amt_musica", "", false);
        TempFolder() { folder.createDirectory(); }
        ~TempFolder() { folder.deleteRecursively(); }
    };

    MusicInstall fakeInstall (const TempFolder& t)
    {
        const auto& model = musicModels().front();
        const auto file = t.folder.getChildFile (model.id).getChildFile (model.fileName);
        file.getParentDirectory().createDirectory();
        file.replaceWithText ("modelo");
        return { juce::File (juce::String::fromUTF8 (AMT_FAKE_MUSIC_ENGINE)), file, &model };
    }

    juce::AudioBuffer<float> beats (double seconds)
    {
        juce::AudioBuffer<float> b (2, static_cast<int> (seconds * musicRate));
        b.clear();
        juce::Random random (4);
        for (double t = 0.25; t < seconds - 0.4; t += 0.25 + 0.25 * random.nextInt (3))
            for (int i = 0; i < 9600; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    b.addSample (ch, static_cast<int> (t * musicRate) + i, 0.4f * std::exp (-static_cast<float> (i) / 1800.0f) * std::sin (0.04f * static_cast<float> (i)));
        return b;
    }

    MusicRequest coverRequest (const char* style, int takes)
    {
        MusicRequest r;
        r.style = style;
        r.source = beats (12.0);
        for (int i = 0; i < takes; ++i)
            r.seeds.push_back (static_cast<juce::uint32> (100 + i));
        r.bpm = 120.0;
        r.key = "A minor";
        r.beatsPerBar = 4;
        return r;
    }

    MusicReport quiet() { return { [] (const juce::String&) {}, [] (double) { return true; } }; }
}

TEST_CASE ("Música con IA: todo lo que se descarga tiene versión, tamaño y huella fijos")
{
    std::set<juce::String> ids;
    for (const auto& m : musicModels())
    {
        const juce::String url (m.url), sha (m.sha256);
        ids.insert (m.id);
        CHECK (library::isAllowedDownloadUrl (m.url));
        CHECK (sha.length() == 64 && sha.containsOnly ("0123456789abcdef"));
        // Un commit entero en la dirección, nunca «main»
        const auto commit = url.fromFirstOccurrenceOf ("/resolve/", false, false).upToFirstOccurrenceOf ("/", false, false);
        CHECK (library::isCommitHash (commit.toStdString()));
        CHECK (url.endsWith (juce::String ("/") + m.fileName));
        CHECK (m.size > 1000000000ll && m.memoryGb >= 6.0);
        CHECK (findMusicModel (m.id) == &m);
    }
    CHECK (ids.size() == musicModels().size());
    CHECK (juce::String (musicEngine().sha256).length() == 64 && juce::String (musicEngine().url).contains (musicEngine().version));
    // El paquete que no es «portable» lleva AVX-512 fijo: se cierra en los procesadores que no lo tienen
    CHECK (juce::String (musicEngine().url).endsWith ("-vulkan-portable.zip"));
    CHECK (findMusicModel ("no-existe") == nullptr);
}

TEST_CASE ("Música con IA: elige el modelo instalado que cabe en la tarjeta")
{
    TempFolder t;
    juce::String error;
    CHECK (! findInstall ({}, error, t.folder) && error.isNotEmpty());
    const auto engine = t.folder.getChildFile ("motor").getChildFile (engineFileName());
    engine.getParentDirectory().createDirectory();
    engine.replaceWithText ("motor");
    CHECK (! findInstall ({}, error, t.folder));
    for (const auto& m : musicModels())
    {
        const auto file = t.folder.getChildFile (m.id).getChildFile (m.fileName);
        file.getParentDirectory().createDirectory();
        file.replaceWithText ("x");
    }
    constexpr juce::int64 gb = 1024ll * 1024 * 1024;
    CHECK (juce::String (findInstall ({}, error, t.folder, 8 * gb)->info->id) == "ace-step-turbo");
    CHECK (juce::String (findInstall ({}, error, t.folder, 17095983104ll)->info->id) == "ace-step-xl-turbo");      // una de 16 GB
    CHECK (juce::String (findInstall ({}, error, t.folder, 4 * gb)->info->id) == "ace-step-turbo");
    CHECK (juce::String (findInstall ("ace-step-turbo", error, t.folder, 17095983104ll)->info->id) == "ace-step-turbo");
    CHECK (! findInstall ("otro", error, t.folder) && error.contains ("ace-step-turbo"));
}

TEST_CASE ("Música con IA: del zip del motor solo sale lo que se usa, y nada fuera de su carpeta")
{
    TempFolder t;
    const auto zipFile = t.folder.getChildFile ("motor.zip");
    const auto add = [] (juce::ZipFile::Builder& b, const juce::String& name) { b.addEntry (std::make_unique<juce::MemoryInputStream> ("contenido", 9, true), 5, name, juce::Time()); };
    {
        juce::ZipFile::Builder b;
        for (const auto* name : { "LICENSE", "vcomp140.dll", "audiocpp_server.exe", "tools/x.py", "model_specs/ace_step.json", "model_specs/otro.json", "../fuera.dll", "sub/otra.dll" })
            add (b, name);
        add (b, engineFileName());
        juce::FileOutputStream out (zipFile);
        CHECK (b.writeToStream (out, nullptr));
    }
    const auto target = t.folder.getChildFile ("instalado");
    CHECK (unpackEngine (zipFile, target).isEmpty());
    juce::StringArray names;
    for (const auto& f : target.findChildFiles (juce::File::findFiles, true))
        names.add (f.getRelativePathFrom (target).replaceCharacter ('\\', '/'));
    names.sort (true);
    juce::StringArray expected { "LICENSE", "instalado.json", "model_specs/ace_step.json", "vcomp140.dll", engineFileName() };
    expected.sort (true);
    CHECK (names == expected);
    CHECK (! t.folder.getChildFile ("fuera.dll").exists());
    CHECK (unpackEngine (zipFile, target).isEmpty());                       // encima de la que hay
    zipFile.replaceWithText ("esto no es un zip");
    CHECK (unpackEngine (zipFile, target).isNotEmpty());
    CHECK (target.getChildFile (engineFileName()).existsAsFile());          // la anterior sigue
}

TEST_CASE ("Música con IA: una descarga a medias que ya está entera se comprueba, y si no coincide se tira")
{
    TempFolder t;
    const juce::String content ("0123456789");
    const auto sha = juce::SHA256 (content.toRawUTF8(), 10).toHexString();
    const auto target = t.folder.getChildFile ("m.gguf"), part = t.folder.getChildFile ("m.gguf.part");
    const char* const url = "https://example.invalid/m.gguf";
    part.replaceWithText (content, false, false, nullptr);
    CHECK (downloadPinned (url, sha, 10, target, {}).isEmpty());
    CHECK (target.loadFileAsString() == content && ! part.exists());
    target.deleteFile();
    part.replaceWithText ("0123456780", false, false, nullptr);
    CHECK (downloadPinned (url, sha, 10, target, {}).isNotEmpty());
    CHECK (! target.exists() && ! part.exists());
    CHECK (downloadPinned ("http://example.com/m.gguf", sha, 10, target, {}).isNotEmpty());       // sin https, no
}

TEST_CASE ("Música con IA: elige la tarjeta de verdad entre lo que lista el motor")
{
    const auto gpu = bestGpuIn (R"(ggml_vulkan: Found 2 Vulkan devices
{"schema_version":1,"devices":[{"backend":"vulkan","index":0,"description":"Integrada","type":"igpu","memory":{"total_bytes":34000000000}},{"backend":"vulkan","index":1,"description":"AMD Radeon RX 9060 XT","type":"gpu","memory":{"total_bytes":17095983104,"free_bytes":16000000000}},{"backend":"cpu","index":0,"type":"cpu","memory":{"total_bytes":99000000000}}]})");
    CHECK (gpu && gpu->index == 1 && gpu->name.contains ("9060") && gpu->totalBytes == 17095983104ll);
    CHECK (! bestGpuIn (R"({"devices":[{"backend":"cpu","index":0,"type":"cpu"}]})"));
    CHECK (! bestGpuIn ("nada"));
    juce::String error;
    CHECK (findGpu (juce::File (juce::String::fromUTF8 (AMT_FAKE_MUSIC_ENGINE)), error)->index == 1);
}

TEST_CASE ("Música con IA: las tomas salen colocadas, al volumen del original y con su duración")
{
    TempFolder t;
    const auto request = coverRequest ("warm «brass» band \"live\" & piano", 3);
    std::vector<MusicTake> takes;
    juce::String warning;
    double last = 0.0;
    bool backwards = false;
    const auto error = generateMusic (fakeInstall (t), request, takes, warning, { [] (const juce::String&) {}, [&] (double p) { backwards = backwards || p < last; last = p; return true; } });
    CHECK (error.isEmpty() && warning.isEmpty());
    REQUIRE (takes.size() == 3);
    CHECK (! backwards && last > 0.999);
    for (std::size_t i = 0; i < takes.size(); ++i)
    {
        const auto& take = takes[i];
        CHECK (take.seed == request.seeds[i]);
        CHECK (take.aligned && std::abs (take.offsetMs - 40.0) < 3.0);
        CHECK (take.audio.getNumSamples() == request.source.getNumSamples());
        CHECK (std::abs (take.audio.getMagnitude (0, take.audio.getNumSamples()) / request.source.getMagnitude (0, request.source.getNumSamples()) - 1.0f) < 0.1f);
        // Corregido el retraso, tiene que ser casi la fuente
        double difference = 0.0, energy = 0.0;
        for (int s = 0; s < take.audio.getNumSamples() - 4800; ++s)
        {
            const double a = request.source.getSample (0, s), b = take.audio.getSample (0, s);
            difference += (a - b) * (a - b);
            energy += a * a;
        }
        CHECK (difference < 0.2 * energy);
    }
}

TEST_CASE ("Música con IA: qué pasa cuando el motor falla, calla o se cancela")
{
    TempFolder t;
    const auto install = fakeInstall (t);
    std::vector<MusicTake> takes;
    juce::String warning;
    // Se acaba la memoria en la segunda: la primera se aprovecha
    CHECK (generateMusic (install, coverRequest ("FALLA", 3), takes, warning, quiet()).isEmpty());
    CHECK (takes.size() == 1 && warning.contains ("memoria"));
    takes.clear();
    CHECK (generateMusic (install, coverRequest ("ROTO", 2), takes, warning, quiet()).contains ("unsupported tensor") && takes.empty());
    CHECK (generateMusic (install, coverRequest ("MUDO", 1), takes, warning, quiet()).isNotEmpty() && takes.empty());

    const auto start = juce::Time::getMillisecondCounter();
    CHECK (generateMusic (install, coverRequest ("LENTO", 1), takes, warning, { {}, [start] (double) { return juce::Time::getMillisecondCounter() - start < 1500; } }).isNotEmpty());
    CHECK (juce::Time::getMillisecondCounter() - start < 8000 && takes.empty());

    auto missing = install;
    missing.model = t.folder.getChildFile ("no-esta.gguf");
    CHECK (generateMusic (missing, coverRequest ("x", 1), takes, warning, quiet()).contains ("does not exist"));

    auto request = coverRequest ("x", 1);
    request.source.setSize (2, static_cast<int> (5.0 * musicRate));
    CHECK (checkRequest (request).isNotEmpty());            // corto
    request.source.setSize (2, static_cast<int> (15.0 * musicRate));
    request.source.clear();
    CHECK (checkRequest (request).isNotEmpty());            // mudo
    CHECK (checkRequest (coverRequest ("  ", 1)).isNotEmpty());

    MusicRequest create;
    create.mode = MusicMode::create;
    create.style = "calm piano";
    create.seconds = 11.5;
    create.seeds = { 1 };
    CHECK (generateMusic (install, create, takes, warning, quiet()).isEmpty());
    CHECK (takes.size() == 1 && takes[0].audio.getNumSamples() == static_cast<int> (11.5 * musicRate));
}

TEST_CASE ("Música con IA: tomas en pistas nuevas, con su ficha, sin tocar lo que había")
{
    TempFolder t;
    studio::StudioEngine engine;
    engine.prepare (musicRate, 512, 0, 2);
    REQUIRE (engine.newProject (t.folder.getChildFile ("cancion")).isEmpty());
    int first = -1, second = -1;
    CHECK (engine.placeRenderedClip (first, "Piano", beats (12.0), 0, {}).isEmpty());
    CHECK (engine.placeRenderedClip (second, "Bajo", beats (12.0), 0, {}).isEmpty());
    CHECK (defaultSourceTracks (engine) == std::vector<int> ({ first, second }));

    juce::AudioBuffer<float> source;
    CHECK (renderSource (engine, { first }, { 0, static_cast<std::int64_t> (12.0 * musicRate) }, source, [] (double) { return true; }).isEmpty());
    CHECK (source.getNumSamples() == static_cast<int> (12.0 * musicRate) && source.getMagnitude (0, source.getNumSamples()) > 0.05f);
    CHECK (renderSource (engine, { first }, { 0, 48000 }, source, [] (double) { return true; }).isNotEmpty());
    CHECK (renderSource (engine, {}, { 0, 48000 * 12 }, source, [] (double) { return true; }).isNotEmpty());

    auto request = coverRequest ("jazz", 2);
    std::vector<MusicTake> takes (2);
    for (auto& take : takes)
        take.audio = beats (12.0);
    takes[0].seed = 7;
    std::vector<PlacedMusic> placed;
    const int before = engine.getNumTracks();
    CHECK (placeMusic (engine, takes, request, musicModels().front(), "IA", 48000, { engine.getTrack (first).id }, true, placed).isEmpty());
    REQUIRE (placed.size() == 2 && engine.getNumTracks() == before + 2);
    CHECK (placed[0].name == "IA" && ! engine.getControls (placed[0].track).mute.load() && engine.getControls (placed[1].track).mute.load());
    CHECK (engine.getControls (first).mute.load() && ! engine.getControls (second).mute.load());
    CHECK (engine.getTrack (placed[0].track).clips[0].start == 48000);
    CHECK (isGeneratedTrack (engine, placed[0].track) && ! isGeneratedTrack (engine, first));
    const auto card = juce::JSON::parse (musicSidecar (engine.getClip (engine.getTrack (placed[0].track).clips[0].clipId)->file));
    CHECK (card.getProperty ("style", {}).toString() == "jazz" && static_cast<int> (card.getProperty ("seed", 0)) == 7);
    // Lo que hizo la IA no se usa de base para la siguiente, y la siguiente no pisa a la anterior
    CHECK (defaultSourceTracks (engine) == std::vector<int> { second });
    placed.clear();
    CHECK (placeMusic (engine, takes, request, musicModels().front(), "IA", 0, {}, false, placed).isEmpty());
    REQUIRE (placed.size() == 2);
    CHECK (placed[0].name == "IA 2" && engine.getControls (placed[0].track).mute.load() && engine.getNumTracks() == before + 4);
}

TEST_CASE ("Música con IA: un trozo de un archivo, en estéreo a 48 kHz y sin pasarse del final")
{
    juce::AudioBuffer<float> mono (1, 44100 * 30);
    for (int i = 0; i < mono.getNumSamples(); ++i)
        mono.setSample (0, i, static_cast<float> (i) / static_cast<float> (mono.getNumSamples()));
    const auto part = sourceFrom (mono, 44100.0, 5.0, 12.0);
    CHECK (part.getNumChannels() == 2 && std::abs (part.getNumSamples() - 12 * 48000) <= 2);
    CHECK (std::abs (part.getSample (0, 48000) - 6.0f / 30.0f) < 0.001f && std::abs (part.getSample (1, 48000) - part.getSample (0, 48000)) < 1.0e-6f);
    CHECK (std::abs (sourceFrom (mono, 44100.0, 20.0, 60.0).getNumSamples() - 10 * 48000) <= 2);
    CHECK (sourceFrom (mono, 44100.0, 31.0, 60.0).getNumSamples() == 0 && sourceFrom ({}, 44100.0, 0.0, 10.0).getNumSamples() == 0);
    CHECK (musicKey ({ 9, true }) == "A minor" && musicKey ({ 6, false }).endsWith (" major") && musicKey ({ 10, false }) == "Bb major");
}

TEST_CASE ("Música con IA: música nueva en una canción vacía")
{
    TempFolder t;
    studio::StudioEngine engine;
    engine.prepare (musicRate, 512, 0, 2);
    REQUIRE (engine.newProject (t.folder.getChildFile ("vacia"), false).isEmpty());
    MusicRequest request;
    request.mode = MusicMode::create;
    request.style = "lofi piano";
    request.seconds = 12.0;
    request.key = musicKey ({ 0, false });
    request.bpm = 100.0;
    request.seeds = { 1, 2 };
    CHECK (requestJson (request, {}).contains ("text2music") && requestJson (request, {}).contains ("C major") && ! requestJson (request, {}).contains ("audio_cover_strength"));
    std::vector<MusicTake> takes;
    juce::String warning;
    REQUIRE (generateMusic (fakeInstall (t), request, takes, warning, {}).isEmpty() && takes.size() == 2);
    std::vector<PlacedMusic> placed;
    CHECK (placeMusic (engine, takes, request, musicModels().front(), "IA", 0, {}, true, placed).isEmpty());
    REQUIRE (engine.getNumTracks() == 2);
    CHECK (! engine.getControls (0).mute.load() && engine.getControls (1).mute.load());
    CHECK (engine.getProjectLength() == static_cast<std::int64_t> (12.0 * musicRate));
}

TEST_CASE ("Música con IA: la letra y su idioma llegan al motor, y sin letra es instrumental")
{
    MusicRequest r;
    r.mode = MusicMode::create;
    r.style = "pop";
    r.seeds = { 1 };
    CHECK (requestJson (r, {}).contains ("[Instrumental]") && ! requestJson (r, {}).contains ("language"));
    r.lyrics = " [verse]\nUna línea «con comillas» \"dobles\"\n ";
    r.language = "es";
    const auto one = (*juce::JSON::parse (requestJson (r, {})).getProperty ("requests", {}).getArray())[0];
    CHECK (one.getProperty ("lyrics", {}).toString() == r.lyrics.trim() && one.getProperty ("language", {}).toString() == "es");
    r.lyrics = juce::String::repeatedString ("a", longestLyrics + 1);
    CHECK (checkRequest (r).isNotEmpty());
    CHECK (lyricsLanguages().size() >= 5);
}

TEST_CASE ("Música con IA: un archivo se ajusta al tempo de la canción y sus golpes caen en los pulsos")
{
    // Un golpe por pulso a 96 BPM, y la canción a 120: se pone en el pulso 8
    for (const double bpm : { 96.0, 62.0 })
    {
        juce::AudioBuffer<float> b (2, static_cast<int> (30.0 * musicRate));
        b.clear();
        juce::Random random (1);
        for (double t = 0.3; t < 29.8; t += 60.0 / bpm)
            for (int i = 0; i < 2400; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    b.addSample (ch, static_cast<int> (t * musicRate) + i, 0.7f * (random.nextFloat() - 0.5f) * std::exp (-static_cast<float> (i) / 500.0f));
        const studio::TempoMap map (120.0, 4);
        const auto fit = fitToTempo (b, map, 4.0);
        REQUIRE (fit.error.isEmpty() && fit.audio.getNumSamples() > 0);
        CHECK (std::abs (fit.ratio - (bpm > 80.0 ? 96.0 / 120.0 : 124.0 / 120.0)) < 0.02);
        // Dónde caen los golpes ahora: la envolvente más fuerte, cerca de un múltiplo de 0,5 s
        int good = 0, all = 0;
        float previous = 0.0f;
        for (int at = 0; at + 240 < fit.audio.getNumSamples(); at += 240)
        {
            const float level = fit.audio.getRMSLevel (0, at, 240);
            if (level > 0.05f && previous < 0.02f)
            {
                const double beat = at / musicRate / 0.5;
                ++all;
                good += std::abs (beat - std::round (beat)) * 0.5 < 0.03 ? 1 : 0;
            }
            previous = level;
        }
        CHECK (all >= 20);
        CHECK (good >= all * 9 / 10);
    }
    juce::AudioBuffer<float> silence (2, static_cast<int> (12.0 * musicRate));
    silence.clear();
    CHECK (fitToTempo (silence, studio::TempoMap(), 0.0).error.isNotEmpty());
}

TEST_CASE ("Música con IA: rehacer un trozo deja lo demás igual y pone las tomas encima de la suya")
{
    TempFolder t;
    studio::StudioEngine engine;
    engine.prepare (44100.0, 512, 0, 2);
    REQUIRE (engine.newProject (t.folder.getChildFile ("rehacer"), false).isEmpty());
    juce::AudioBuffer<float> song (2, 44100 * 90);
    juce::Random random (9);
    for (int i = 0; i < song.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            song.setSample (ch, i, 0.05f * (random.nextFloat() - 0.5f));
    REQUIRE (engine.addRenderedClip ("Guitarra", song, 44100).isEmpty());
    const auto clip = engine.getTrack (0).clips.front();
    RedoPlan plan;
    CHECK (planRedo (*engine.getClip (clip.clipId), clip, 0, 44100, plan).isNotEmpty());          // solo hay aire
    REQUIRE (planRedo (*engine.getClip (clip.clipId), clip, 44100 * 50, 44100 * 54, plan).isEmpty());
    CHECK (std::abs (plan.from - 30.0) < 0.001 && std::abs (plan.to - 34.0) < 0.001 && plan.position == 44100 * 50 && std::abs (plan.source.getNumSamples() - 64 * 48000) < 4);

    MusicRequest request;
    request.mode = MusicMode::redo;
    request.style = "acoustic guitar";
    request.source = plan.source;
    request.redoFrom = plan.from;
    request.redoTo = plan.to;
    request.seeds = { 5, 6 };
    std::vector<MusicTake> takes;
    juce::String warning;
    REQUIRE (generateMusic (fakeInstall (t), request, takes, warning, {}).isEmpty() && takes.size() == 2);
    CHECK (std::abs (takes[0].audio.getNumSamples() - 4 * 48000) < 4);
    // Entró subido a casi tope de escala y vuelve a su volumen
    CHECK (takes[0].gainDb < -20.0);
    REQUIRE (placeRedo (engine, takes, request, musicModels().front(), 0, plan.position).isEmpty());
    REQUIRE (engine.getTrack (0).clips.size() == 3 && engine.getNumTracks() == 1);
    const auto& top = engine.getTrack (0).clips.back();
    CHECK (top.start == 44100 * 50 && std::abs (top.length - 44100 * 4) < 4 && musicSidecar (engine.getClip (top.clipId)->file).existsAsFile());
    CHECK (engine.undo() && engine.getTrack (0).clips.size() == 1);
    request.redoTo = request.redoFrom + 0.5;
    CHECK (checkRequest (request).isNotEmpty());
}
