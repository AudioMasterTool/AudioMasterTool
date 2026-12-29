// Zip para compartir una canción: que lleve lo que usa, que se abra igual y que uno manipulado no salga de su carpeta.
#include "TestFramework.h"

#include "library/PortablePath.h"
#include "studio/ProjectPackage.h"
#include "studio/StudioEngine.h"

using namespace amt;

namespace
{
    struct Box
    {
        juce::File root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-zip-" + juce::Uuid().toString());
        Box() { root.createDirectory(); }
        ~Box()
        {
            library::portable::setLibraryFolders ({});
            root.deleteRecursively();
        }
        juce::File text (const juce::String& path, const juce::String& content) const
        {
            const auto f = root.getChildFile (path);
            f.getParentDirectory().createDirectory();
            f.replaceWithText (content);
            return f;
        }
    };

    juce::StringArray namesIn (const juce::File& zipFile)
    {
        juce::ZipFile zip (zipFile);
        juce::StringArray names;
        for (int i = 0; i < zip.getNumEntries(); ++i)
            names.add (zip.getEntry (i)->filename);
        names.sort (false);
        return names;
    }

    juce::File makeZip (const juce::File& target, const std::vector<std::pair<juce::String, juce::String>>& entries)
    {
        juce::ZipFile::Builder builder;
        for (const auto& [path, content] : entries)
            builder.addEntry (std::make_unique<juce::MemoryInputStream> (content.toRawUTF8(), content.getNumBytesAsUTF8(), true), 5, path, juce::Time::getCurrentTime());
        juce::FileOutputStream out (target);
        builder.writeToStream (out, nullptr);
        return target;
    }

    const char* const emptyProject = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n<AMTPROJECT version=\"1\" tempo=\"100.0\"/>\n";
}

TEST_CASE ("Zip para compartir: solo lo que usa la canción, y se abre igual")
{
    Box b;
    studio::StudioEngine e;
    e.prepare (48000.0, 256, 0, 0);
    const auto folder = b.root.getChildFile (juce::String::fromUTF8 ("Canción ñ"));
    REQUIRE (e.newProject (folder, false).isEmpty());
    juce::AudioBuffer<float> audio (1, 48000);
    for (int i = 0; i < audio.getNumSamples(); ++i)
        audio.setSample (0, i, static_cast<float> (i % 100) * 0.005f);
    REQUIRE (e.addRenderedClip ("Toma", audio, 0).isEmpty());
    REQUIRE (e.addRenderedClip ("Descartada", audio, 0).isEmpty());
    const auto discarded = e.getClip (e.getTrack (1).clips[0].clipId)->file.getFileName();
    e.removeTrack (1);
    const auto used = e.getClip (e.getTrack (0).clips[0].clipId)->file;
    used.withFileExtension (".amtpitch").replaceWithText ("<PITCH source=\"Audio/de-antes.wav\"/>");
    folder.getChildFile ("Audio/de-antes.wav").replaceWithText ("x");
    REQUIRE (e.saveProject().isEmpty());

    const auto zip = b.root.getChildFile ("para ti.zip");
    studio::PackageReport report;
    REQUIRE (studio::packProject (folder, zip, {}, {}, report).isEmpty());
    const auto names = namesIn (zip);
    const auto inside = folder.getFileName() + "/";
    CHECK (names.contains (inside + "project.xml"));
    CHECK (names.contains (inside + "Audio/" + used.getFileName()));
    CHECK (names.contains (inside + "Audio/" + used.withFileExtension (".amtpitch").getFileName()));
    CHECK (names.contains (inside + "Audio/de-antes.wav"));
    CHECK (! names.contains (inside + "Audio/" + discarded));
    CHECK (names.size() == 4 && report.files == 4);
    CHECK (report.missing.isEmpty() && report.notIncluded.isEmpty());

    juce::File opened;
    const auto parent = b.root.getChildFile ("Proyectos");
    parent.createDirectory();
    REQUIRE (studio::unpackProject (zip, parent, {}, opened).isEmpty());
    CHECK (opened == parent.getChildFile ("para ti"));
    REQUIRE (e.openProject (opened).isEmpty());
    REQUIRE (e.getNumTracks() == 1 && e.getTrack (0).clips.size() == 1);
    const auto clip = e.getClip (e.getTrack (0).clips[0].clipId);
    REQUIRE (clip != nullptr && clip->memory->getNumSamples() == 48000);
    CHECK (std::abs (clip->memory->getSample (0, 77) - audio.getSample (0, 77)) < 1.0e-5f);
    // Otra vez: no pisa la que ya hay
    juce::File again;
    REQUIRE (studio::unpackProject (zip, parent, {}, again).isEmpty());
    CHECK (again != opened);
    e.closeProject();
}

TEST_CASE ("Zip para compartir: instrumentos propios dentro, los del catálogo por su nombre")
{
    Box b;
    const auto mine = b.text ("Mis sonidos/Raro/Programas/raro.sfz", "<control> default_path=../Muestras/\n<region> sample=a.wav key=60\n<region> sample=no-esta.wav key=61\n");
    b.text ("Mis sonidos/Raro/Muestras/a.wav", "aaaa");
    b.text ("Mis sonidos/Raro/Muestras/no-usada.wav", "bbbb");
    const auto known = b.text ("Mis sonidos/mc-club/kit.sfz", "<region> sample=*sine\n");
    library::portable::setLibraryFolders ({ b.root.getChildFile ("Mis sonidos") });
    const auto track = [] (int id, const juce::String& location, const juce::String& name)
    {
        return "<TRACK id=\"" + juce::String (id) + "\" name=\"t\" source=\"midi\"><CHAIN><PLUGIN name=\"Eco raro\"/></CHAIN><INSTRUMENT kind=\"0\" location=\"" + location + "\" name=\"" + name + "\"/></TRACK>";
    };
    b.text ("Tema/project.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n<AMTPROJECT version=\"1\" tempo=\"100.0\">" + track (1, mine.getFullPathName(), "raro")
                                    + track (2, known.getFullPathName(), "kit") + track (3, mine.getFullPathName(), "raro") + "</AMTPROJECT>\n");
    studio::PackageOptions options;
    juce::StringArray asked;
    options.isDownloadable = [&asked] (const juce::String& location) { asked.add (location); return location.contains ("mc-club/"); };
    studio::PackageReport report;
    const auto zip = b.root.getChildFile ("tema.zip");
    REQUIRE (studio::packProject (b.root.getChildFile ("Tema"), zip, options, {}, report).isEmpty());
    const auto names = namesIn (zip);
    CHECK (names.contains ("Tema/Instrumentos/raro/Programas/raro.sfz"));
    CHECK (names.contains ("Tema/Instrumentos/raro/Muestras/a.wav"));
    CHECK (names.size() == 3);
    CHECK (report.included == juce::StringArray ("raro"));
    CHECK (report.downloadable == juce::StringArray ("kit"));
    CHECK (report.notIncluded == juce::StringArray ("Eco raro (VST3)"));

    juce::File opened;
    REQUIRE (studio::unpackProject (zip, b.root.getChildFile ("Otro equipo"), {}, opened).isNotEmpty() || opened.exists());
    if (! opened.exists())
    {
        b.root.getChildFile ("Otro equipo").createDirectory();
        REQUIRE (studio::unpackProject (zip, b.root.getChildFile ("Otro equipo"), {}, opened).isEmpty());
    }
    const auto xml = juce::XmlDocument::parse (opened.getChildFile ("project.xml"));
    REQUIRE (xml != nullptr);
    CHECK (xml->getIntAttribute ("version") == library::portable::projectVersionWithPortablePaths);
    CHECK (! xml->toString().contains (b.root.getFileName()));         // ninguna ruta de este equipo
    const auto location = xml->getChildElement (0)->getChildByName ("INSTRUMENT")->getStringAttribute ("location");
    CHECK (juce::File (library::portable::resolve (location, opened)) == opened.getChildFile ("Instrumentos/raro/Programas/raro.sfz"));

    // Sin instrumentos: se dice cuál hay que tener
    options.includeInstruments = false;
    studio::PackageReport without;
    REQUIRE (studio::packProject (b.root.getChildFile ("Tema"), zip, options, {}, without).isEmpty());
    CHECK (without.included.isEmpty() && without.notIncluded.contains ("raro"));
    CHECK (namesIn (zip).size() == 1);
}

TEST_CASE ("Zip para compartir: cancelar no deja nada y las tomas que faltan se dicen")
{
    Box b;
    b.text ("Tema/project.xml", "<?xml version=\"1.0\"?>\n<AMTPROJECT version=\"1\"><TRACK id=\"1\"><CLIP file=\"Audio/hay.wav\"/><CLIP file=\"Audio/falta.wav\"/><CLIP file=\"../../fuera.wav\"/></TRACK></AMTPROJECT>");
    b.text ("Tema/Audio/hay.wav", juce::String::repeatedString ("x", 100000));
    b.text ("fuera.wav", "secreto");
    const auto zip = b.root.getChildFile ("tema.zip");
    studio::PackageReport report;
    CHECK (studio::packProject (b.root.getChildFile ("Tema"), zip, {}, [] (double) { return false; }, report).isNotEmpty());
    CHECK (! zip.exists() && b.root.findChildFiles (juce::File::findFiles, false, "*.amtpart").isEmpty());
    report = {};
    REQUIRE (studio::packProject (b.root.getChildFile ("Tema"), zip, {}, {}, report).isEmpty());
    CHECK (report.missing == juce::StringArray ("Audio/falta.wav"));
    CHECK (namesIn (zip).size() == 2);                 // y nada de fuera de la carpeta
    CHECK (studio::packProject (b.root.getChildFile ("Tema"), b.root.getChildFile ("Tema/dentro.zip"), {}, {}, report).isNotEmpty());
}

TEST_CASE ("Abrir un zip: los que no son una canción o quieren salir de su carpeta se rechazan enteros")
{
    Box b;
    const auto parent = b.root.getChildFile ("Proyectos");
    parent.createDirectory();
    const auto rejected = [&] (const juce::File& zip)
    {
        juce::File folder;
        const bool failed = studio::unpackProject (zip, parent, {}, folder).isNotEmpty();
        return failed && folder == juce::File() && parent.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0;
    };
    CHECK (rejected (b.text ("no-es.zip", "hola")));
    CHECK (rejected (makeZip (b.root.getChildFile ("sin.zip"), { { "foto.txt", "x" } })));
    CHECK (rejected (makeZip (b.root.getChildFile ("falso.zip"), { { "project.xml", "<OTRACOSA/>" } })));
    CHECK (rejected (makeZip (b.root.getChildFile ("sube.zip"), { { "a/project.xml", emptyProject }, { "a/../../fuera.txt", "x" } })));
    CHECK (rejected (makeZip (b.root.getChildFile ("disco.zip"), { { "a/project.xml", emptyProject }, { "a/C:/fuera.txt", "x" } })));
    CHECK (! b.root.getChildFile ("fuera.txt").exists());

    // Suelto (sin carpeta) o hecho con el Explorador también vale
    juce::File folder;
    REQUIRE (studio::unpackProject (makeZip (b.root.getChildFile ("suelto.zip"), { { "project.xml", emptyProject }, { "Audio/a.txt", "x" } }), parent, {}, folder).isEmpty());
    CHECK (folder.getChildFile ("Audio/a.txt").existsAsFile());
}

TEST_CASE ("Abrir dos veces el zip de una canción con la hora en el nombre: el punto no es una extensión")
{
    Box b;
    const auto zip = makeZip (b.root.getChildFile (juce::String::fromUTF8 ("Canción 11.15.zip")), { { "project.xml", emptyProject } });
    const auto projects = b.root.getChildFile ("Proyectos");
    projects.createDirectory();
    juce::File first, second, third;
    REQUIRE (studio::unpackProject (zip, projects, {}, first).isEmpty());
    REQUIRE (studio::unpackProject (zip, projects, {}, second).isEmpty());
    REQUIRE (studio::unpackProject (zip, projects, {}, third).isEmpty());
    REQUIRE (first.getFileName() == juce::String::fromUTF8 ("Canción 11.15"));
    REQUIRE (second.getFileName() == juce::String::fromUTF8 ("Canción 11.15 (2)"));
    REQUIRE (third.getFileName() == juce::String::fromUTF8 ("Canción 11.15 (3)"));
}
