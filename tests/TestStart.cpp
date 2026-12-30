// Pantalla de arranque: herramientas elegidas, canciones recientes y plantillas incluidas.
#include "TestFramework.h"
#include "app/RecentSongs.h"
#include "app/SongTemplates.h"
#include "app/ToolCatalog.h"
#include "studio/StudioEngine.h"

#include <set>

using namespace amt;

namespace
{
    struct Fixture
    {
        juce::TemporaryFile file { ".settings" };
        juce::PropertiesFile settings { file.getFile(), {} };
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-pruebas-arranque").getNonexistentSibling();
        Fixture() { folder.createDirectory(); }
        ~Fixture() { folder.deleteRecursively(); }

        juce::File song (const char* name, int daysAgo) const
        {
            const auto f = folder.getChildFile (name);
            f.createDirectory();
            const auto xml = f.getChildFile ("project.xml");
            xml.replaceWithText ("<AMTPROJECT/>");
            xml.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::days (daysAgo));
            return f;
        }
    };
}

TEST_CASE ("herramientas: el catálogo y los perfiles cuadran")
{
    std::set<juce::String> ids;
    for (const auto& t : app::tools())
    {
        CHECK (ids.insert (t.id).second);
        for (const auto* needed : t.needs)
            CHECK (app::findTool (needed) != nullptr);
    }
    juce::StringArray covered;
    for (const auto& p : app::profiles())
        for (const auto* tool : p.tools)
        {
            const auto* found = app::findTool (tool);
            CHECK (found != nullptr && ! found->alwaysShown());
            covered.addIfNotAlreadyThere (tool);
        }
    CHECK (covered.size() == app::allChoosableTools().size());      // ninguna se queda sin perfil
}

TEST_CASE ("herramientas: se guarda lo que se quita, así que las nuevas se ven")
{
    Fixture f;
    CHECK (app::chosenTools (f.settings) == app::allChoosableTools());
    const auto dj = app::toolsOfProfiles ({ "dj" });
    CHECK (dj.contains ("dj") && ! dj.contains ("studio"));
    app::setChosenTools (f.settings, dj);
    CHECK (app::chosenTools (f.settings) == dj);
    CHECK (app::profilesIn (dj) == juce::StringArray { "dj" });
    app::setChosenTools (f.settings, app::allChoosableTools());
    CHECK (app::chosenTools (f.settings) == app::allChoosableTools());
}

TEST_CASE ("canciones recientes: la más nueva primero, sin repetir y sin las que ya no están")
{
    Fixture f;
    const auto projects = f.folder.getChildFile ("Proyectos");
    projects.createDirectory();
    const auto a = f.song ("Proyectos/A", 3), b = f.song ("Proyectos/B", 1), other = f.song ("Fuera", 2);
    f.folder.getChildFile ("Proyectos/Vacia").createDirectory();
    app::rememberSong (f.settings, a);
    app::rememberSong (f.settings, other);
    CHECK (app::lastSong (f.settings) == other);

    auto list = app::recentSongs (f.settings, { projects });
    CHECK (list.size() == 3);
    CHECK (list.size() == 3 && list[0].folder == b && list[1].folder == other && list[2].folder == a);

    app::forgetSong (f.settings, b);
    app::forgetSong (f.settings, other);
    CHECK (app::recentSongs (f.settings, { projects }).size() == 1);
    CHECK (app::lastSong (f.settings) == juce::File());
    CHECK (b.getChildFile ("project.xml").existsAsFile());           // la canción no se toca
    app::rememberSong (f.settings, b);                               // al volver a abrirla, vuelve
    CHECK (app::recentSongs (f.settings, { projects }).size() == 2);
    a.deleteRecursively();
    CHECK (app::recentSongs (f.settings, { projects }).size() == 1);
}

TEST_CASE ("plantillas: todas crean un proyecto que se abre igual")
{
    Fixture f;
    studio::StudioEngine st;
    st.prepare (48000.0, 512, 0, 0);
    const std::map<juce::String, int> tracks { { "usual", 3 }, { "empty", 0 }, { "midi", 6 }, { "band", 9 }, { "backing", 2 }, { "podcast", 3 } };
    CHECK (app::songTemplates().size() == tracks.size());
    for (const auto& t : app::songTemplates())
    {
        app::NewSong song;
        song.templateId = t.id;
        song.bpm = 92.5;
        song.beatsPerBar = 3;
        const auto xml = app::projectFor (song);
        CHECK (xml != nullptr);
        const auto folder = f.folder.getChildFile (t.id);
        CHECK (st.newProject (folder, *xml).isEmpty());
        CHECK (st.getNumTracks() == tracks.at (t.id));
        CHECK_NEAR (st.getTempo(), 92.5, 1.0e-6);
        CHECK (st.getBeatsPerBar() == 3);
        st.closeProject();
        CHECK (st.openProject (folder).isEmpty());
        CHECK (st.getNumTracks() == tracks.at (t.id));
    }
}

TEST_CASE ("plantillas: el grupo va a su bus y la reverb solo da el efecto")
{
    Fixture f;
    studio::StudioEngine st;
    st.prepare (48000.0, 512, 0, 0);
    app::NewSong song;
    song.templateId = "band";
    CHECK (st.newProject (f.folder.getChildFile ("banda"), *app::projectFor (song)).isEmpty());
    int bus = 0, reverb = 0;
    for (int i = 0; i < st.getNumTracks(); ++i)
        if (st.getTrack (i).isBus())
            (bus == 0 ? bus : reverb) = st.getTrack (i).id;
    CHECK (bus != 0 && reverb != 0);
    for (int i = 0; i < 3; ++i)
        CHECK (st.getTrack (i).outputBus == bus);
    CHECK (st.getTrack (6).sends.size() == 1 && st.getTrack (6).sends.front().busId == reverb);
    CHECK (st.getTrack (2).stereoInput && st.getTrack (2).inputChannel == 2);
}

TEST_CASE ("plantillas: un archivo que no es una plantilla no crea nada")
{
    Fixture f;
    app::NewSong song;
    song.templateFile = f.folder.getChildFile ("mala.xml");
    song.templateFile.replaceWithText ("<OTRACOSA/>");
    CHECK (app::projectFor (song) == nullptr);
}
