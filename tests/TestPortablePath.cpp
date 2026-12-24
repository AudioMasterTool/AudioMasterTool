#include "TestFramework.h"

#include "library/ContentCatalog.h"
#include "library/LibraryIndex.h"
#include "library/PortablePath.h"
#include "studio/StudioEngine.h"

#include <juce_core/juce_core.h>

using namespace amt;
using namespace amt::library;

namespace
{
    /** Carpeta temporal con una biblioteca y un proyecto; deja las carpetas de la biblioteca como estaban. */
    struct Sandbox
    {
        juce::File root = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("amt-rutas-" + juce::Uuid().toString());
        Sandbox() { root.createDirectory(); }
        ~Sandbox()
        {
            portable::setLibraryFolders ({});
            root.deleteRecursively();
        }

        juce::File file (const juce::String& path, const juce::String& text = "<region> sample=*sine\n") const
        {
            const auto f = root.getChildFile (path);
            f.getParentDirectory().createDirectory();
            f.replaceWithText (text);
            return f;
        }
    };

    const char* const carlosPath = "C:\\Users\\persona\\Documents\\AudioMasterTool\\Biblioteca\\mc-club\\mc-club-drums\\mc-club-drums.sfz";

    juce::String projectText (const juce::String& location)
    {
        return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n<AMTPROJECT version=\"1\" tempo=\"124.0\" beatsPerBar=\"4\">\n"
               "  <MASTER><CHAIN/></MASTER>\n"
               "  <TRACK id=\"1\" name=\"Bater\xc3\xad" "a\" source=\"midi\"><CHAIN/><INSTRUMENT kind=\"2\" location=\"" + location
               + "\" name=\"mc-club-drums\" program=\"-1\" drums=\"1\"/></TRACK>\n</AMTPROJECT>\n";
    }

    juce::String savedLocation (const juce::File& projectXml)
    {
        const auto xml = juce::XmlDocument::parse (projectXml);
        const auto* track = xml != nullptr ? xml->getChildByName ("TRACK") : nullptr;
        const auto* instrument = track != nullptr ? track->getChildByName ("INSTRUMENT") : nullptr;
        return instrument != nullptr ? instrument->getStringAttribute ("location") : juce::String ("(nada)");
    }
}

TEST_CASE ("Rutas portatiles: de una ruta completa a la que se guarda")
{
    Sandbox s;
    const auto inLibrary = s.file ("Mis muestras/Pianos/viejo.sfz");
    const auto inProject = s.file ("Cancion/Instrumentos/mio.sfz");
    portable::setLibraryFolders ({ s.root.getChildFile ("Mis muestras") });

    CHECK (portable::toPortable (inLibrary.getFullPathName()) == "library:Mis muestras/Pianos/viejo.sfz");
    CHECK (portable::toPortable (inProject.getFullPathName(), s.root.getChildFile ("Cancion")) == "project:Instrumentos/mio.sfz");
    CHECK (portable::resolve ("library:Mis muestras/Pianos/viejo.sfz") == inLibrary.getFullPathName());
    CHECK (portable::resolve ("project:Instrumentos/mio.sfz", s.root.getChildFile ("Cancion")) == inProject.getFullPathName());

    // La carpeta más larga manda
    portable::setLibraryFolders ({ s.root.getChildFile ("Mis muestras"), s.root.getChildFile ("Mis muestras/Pianos") });
    CHECK (portable::toPortable (inLibrary.getFullPathName()) == "library:Pianos/viejo.sfz");
    CHECK (portable::resolve ("library:Pianos/viejo.sfz") == inLibrary.getFullPathName());

    const auto content = portable::contentRoot().getChildFile ("mc-club/a/b.sfz").getFullPathName();
    CHECK (portable::toPortable (content) == "library:mc-club/a/b.sfz");

    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Descargas/suelto.sfz");
    CHECK (portable::toPortable (home.getFullPathName()) == "home:Descargas/suelto.sfz");

    // De este equipo pero fuera de la biblioteca, del proyecto y de la carpeta personal: la ruta completa, que sí se encuentra
    portable::setLibraryFolders ({});
    const auto outside = s.file ("Sueltos/x.sfz").getFullPathName();
    CHECK (portable::resolve (portable::toPortable (outside)) == outside);

    // Lo que no es una ruta pasa tal cual, y pasar dos veces no cambia nada
    for (const char* text : { "", "VST3-Dexed-1a2b3c4d-44657864", "library:mc-club/a/b.sfz", "project:x.sfz" })
        CHECK (portable::toPortable (text) == text);
    CHECK (portable::resolve ("VST3-Dexed-1a2b3c4d-44657864") == "VST3-Dexed-1a2b3c4d-44657864");
}

TEST_CASE ("Rutas portatiles: proyectos de otro ordenador")
{
    CHECK (portable::toPortable (carlosPath) == "library:mc-club/mc-club-drums/mc-club-drums.sfz");
    CHECK (portable::toPortable ("C:\\Users\\persona\\Downloads\\x.sfz") == "home:Downloads/x.sfz");
    CHECK (portable::toPortable ("D:\\Muestras\\x.sfz") == "D:\\Muestras\\x.sfz");
    CHECK (portable::packageOf (portable::toPortable (carlosPath)) == "mc-club");

    // No está aquí: queda la ruta portátil, sin el usuario
    Sandbox s;
    CHECK (portable::resolve (carlosPath) == "library:mc-club/mc-club-drums/mc-club-drums.sfz");

    // Está en una carpeta de la biblioteca de este ordenador
    const auto here = s.file ("Sonidos/mc-club/mc-club-drums/mc-club-drums.sfz");
    portable::setLibraryFolders ({ s.root.getChildFile ("Sonidos") });
    CHECK (portable::resolve (carlosPath) == here.getFullPathName());
    portable::setLibraryFolders ({ s.root.getChildFile ("Sonidos/mc-club") });
    CHECK (portable::resolve (carlosPath) == here.getFullPathName());

    // Una biblioteca propia, por el nombre de su carpeta
    const auto own = s.file ("Otra/Pianos/viejo.sfz");
    portable::setLibraryFolders ({ s.root.getChildFile ("Otra/Pianos") });
    CHECK (portable::resolve ("D:\\Audio\\Pianos\\viejo.sfz") == own.getFullPathName());
}

TEST_CASE ("Rutas portatiles: otros nombres de un mismo paquete")
{
    Sandbox s;
    const auto here = s.file ("shiny-guitar/Programs/main.sfz");
    portable::setLibraryFolders ({ s.root.getChildFile ("shiny-guitar") });
    CHECK (portable::resolve ("library:karoryfer-shinyguitar/Programs/main.sfz") == here.getFullPathName());

    CHECK (findContentForFolder ("karoryfer-shinyguitar") == findContent ("shiny-guitar"));
    CHECK (findContentForFolder ("nada") == nullptr);
    const auto names = equivalentContentIds ("shiny-guitar");
    CHECK (names.size() == 2 && names[0] == "shiny-guitar" && names[1] == "karoryfer-shinyguitar");
    CHECK (equivalentContentIds ("nada").size() == 1);
}

TEST_CASE ("Rutas portatiles: no salen de su carpeta")
{
    Sandbox s;
    s.file ("fuera.sfz");
    s.file ("Cancion/dentro.sfz");
    const auto project = s.root.getChildFile ("Cancion");
    portable::setLibraryFolders ({ project });
    for (const char* text : { "project:../fuera.sfz", "library:Cancion/../../fuera.sfz", "home:../../etc/passwd", "library:C:/x.sfz", "library:" })
        CHECK (portable::resolve (text, project) == text);
}

TEST_CASE ("Plugins: el mismo aunque este en otra carpeta")
{
    CHECK (pluginIdentity ("VST3-Dexed-1a2b3c4d-44657864") == "VST3-Dexed-44657864");
    CHECK (pluginIdentity ("VST3-Un-Nombre-Raro-ff-12") == "VST3-Un-Nombre-Raro-12");
    CHECK (pluginIdentity ("cualquiera").empty());
    CHECK (pluginIdentity ("").empty());
    CHECK (pluginIdentity ("VST3-Dexed-zz-44").empty());

    LibraryIndex index;
    index.add ({ EntryKind::pluginEffect, "Eco", "VST3-Eco-aaaa-1234", {}, {}, false });
    CHECK (index.find (EntryKind::pluginEffect, "VST3-Eco-bbbb-1234") == nullptr);
    CHECK (index.findAnywhere (EntryKind::pluginEffect, "VST3-Eco-bbbb-1234") != nullptr);
    CHECK (index.findAnywhere (EntryKind::pluginEffect, "VST3-Eco-bbbb-9999") == nullptr);
    CHECK (index.findAnywhere (EntryKind::pluginInstrument, "VST3-Eco-bbbb-1234") == nullptr);

    CHECK (findContentForPlugin ("Surge XT") == findContent ("surge-xt"));
    CHECK (findContentForPlugin ("Dragonfly Hall Reverb") == findContent ("dragonfly-reverb"));
    CHECK (findContentForPlugin ("Otro") == nullptr);
    CHECK (findContentForPlugin ("") == nullptr);
}

TEST_CASE ("Rutas portatiles: convertir un proyecto guardado")
{
    Sandbox s;
    const auto xml = s.file ("Cancion/project.xml", projectText (carlosPath));
    const auto before = xml.loadFileAsString();
    CHECK (portable::convertProjectFile (xml, false) == 1);
    CHECK (xml.loadFileAsString() == before);
    CHECK (portable::convertProjectFile (xml, true) == 1);
    CHECK (! xml.loadFileAsString().contains ("persona"));
    CHECK (savedLocation (xml) == "library:mc-club/mc-club-drums/mc-club-drums.sfz");
    CHECK (juce::XmlDocument::parse (xml)->getIntAttribute ("version") == 4);
    CHECK (portable::convertProjectFile (xml, true) == 0);
    CHECK (portable::convertProjectFile (s.file ("Cancion/project_roto.xml", "<AMTPROJECT"), true) == -1);
    CHECK (portable::convertProjectFile (s.file ("Cancion/project_otro.xml", "<OTRO/>"), true) == -1);
}

TEST_CASE ("Estudio: abrir la cancion de otro, saber que falta y cargarlo al aparecer")
{
    Sandbox s;
    const auto project = s.root.getChildFile ("Cancion");
    s.file ("Cancion/project.xml", projectText (carlosPath));
    s.file ("Cancion/Copias de seguridad/project 2026-12-20 10-00-00.xml", projectText (carlosPath));

    studio::StudioEngine engine;
    engine.prepare (48000.0, 512, 0, 0);
    juce::StringArray asked;
    engine.setInstrumentLoader ([&asked] (const studio::InstrumentRef& ref, double, int,
                                          std::function<void (std::unique_ptr<instruments::Instrument>, const juce::String&)> done)
    {
        asked.add (ref.location);
        const bool here = juce::File::isAbsolutePath (ref.location) && juce::File (ref.location).existsAsFile();
        done (here ? instruments::createBuiltinInstrument() : nullptr, {});
    });

    CHECK (engine.openProject (project).isEmpty());
    REQUIRE (engine.getMissingInstruments().size() == 1);
    CHECK (engine.getMissingInstruments()[0].ref.location == "library:mc-club/mc-club-drums/mc-club-drums.sfz");
    CHECK (engine.takeWarnings().isEmpty());           // sin motivo no hay aviso: lo cuenta la interfaz

    // Guardar sin el instrumento no lo pierde, y limpia también las copias
    CHECK (engine.saveProject().isEmpty());
    CHECK (savedLocation (project.getChildFile ("project.xml")) == "library:mc-club/mc-club-drums/mc-club-drums.sfz");
    for (const auto& f : project.findChildFiles (juce::File::findFiles, true, "*.xml"))
        CHECK (! f.loadFileAsString().contains ("persona"));

    // Aparece (una descarga que termina): se carga sin tocar el proyecto
    const auto here = s.file ("Biblio/mc-club/mc-club-drums/mc-club-drums.sfz");
    portable::setLibraryFolders ({ s.root.getChildFile ("Biblio/mc-club") });
    engine.retryInstrument (engine.getMissingInstruments()[0].trackId);
    CHECK (engine.getMissingInstruments().empty());
    CHECK (asked[asked.size() - 1] == here.getFullPathName());
    CHECK (! engine.isDirty());
    CHECK (engine.getTrackInstrumentRef (0).location == here.getFullPathName());

    // Y vuelve a guardarse con la ruta portátil
    engine.markDirty();
    CHECK (engine.saveProject().isEmpty());
    CHECK (savedLocation (project.getChildFile ("project.xml")) == "library:mc-club/mc-club-drums/mc-club-drums.sfz");
    CHECK (juce::XmlDocument::parse (project.getChildFile ("project.xml"))->getIntAttribute ("version") == 4);
}

TEST_CASE ("Estudio: un proyecto sin instrumentos de la biblioteca no pide la version nueva")
{
    Sandbox s;
    studio::StudioEngine engine;
    engine.prepare (48000.0, 512, 0, 0);
    s.file ("Cancion/project.xml", projectText ("").replace ("kind=\"2\"", "kind=\"builtin\""));
    CHECK (engine.openProject (s.root.getChildFile ("Cancion")).isEmpty());
    CHECK (engine.saveProject().isEmpty());
    CHECK (juce::XmlDocument::parse (s.root.getChildFile ("Cancion/project.xml"))->getIntAttribute ("version") == 1);
}

TEST_CASE ("Catalogo: paquetes del proyecto y ajustes")
{
    int packs = 0, adjusted = 0;
    for (const auto& item : contentCatalog())
    {
        if (item.kind == ContentKind::sampleArchive)
        {
            ++packs;
            CHECK (archiveTargetPath (item, "mc-club-bass/mc-club-bass.sfz") == "mc-club-bass/mc-club-bass.sfz");
            CHECK (archiveTargetPath (item, "../x.sfz").empty());
        }
        CHECK (item.adjustUrl.empty() == item.adjustSha256.empty());
        if (! item.adjustUrl.empty())
        {
            ++adjusted;
            CHECK (isAllowedDownloadUrl (item.adjustUrl) && item.adjustSha256.size() == 64);
        }
        for (const auto& alias : item.aliases)
            CHECK (findContent (alias) == nullptr);
    }
    CHECK (packs == 6);
    CHECK (adjusted == 6);
}
