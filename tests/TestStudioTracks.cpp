// Carpetas, VCA, grupos, varias tomas a la vez, edición ripple, carriles de tomas y pedales de una toma.
#include "TestFramework.h"
#include "fx/EffectChain.h"
#include "studio/ProjectPackage.h"
#include "studio/StudioEngine.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <thread>
#include <vector>

using namespace amt;
using studio::AutomationId;
using studio::AutomationTarget;
using Engine = studio::StudioEngine;
using Ripple = studio::StudioEngine::Ripple;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;
    const AutomationId volumeId { AutomationTarget::volume, 0, {} };
    const AutomationId muteId { AutomationTarget::mute, 0, {} };

    bool near (float a, float b, float tolerance = 1.0e-4f) { return std::abs (a - b) <= tolerance; }

    struct Room
    {
        Engine st;
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-pruebas-pistas").getNonexistentSibling();

        Room()
        {
            st.prepare (rate, block, 0, 0);
            CHECK (st.newProject (folder).isEmpty());
            while (st.getNumTracks() > 0)
                st.removeTrack (0);
            st.setClickEnabled (false);
            st.setCountInBars (0);
            st.setPanLaw (studio::PanLaw::balance);
            st.setMasterVolume (1.0f);
        }
        ~Room()
        {
            st.closeProject();
            folder.deleteRecursively();
        }

        int add (const char* name, int samples, const std::function<float (int)>& fn, std::int64_t at = 0)
        {
            const int t = st.addTrack (name, studio::TrackSource::none, 0, false);
            st.getControls (t).volume.store (1.0f);
            put (t, samples, fn, at);
            return t;
        }
        int addConstant (const char* name, float value, int samples = 48000) { return add (name, samples, [value] (int) { return value; }); }
        void put (int track, int samples, const std::function<float (int)>& fn, std::int64_t at)
        {
            juce::AudioBuffer<float> b (2, samples);
            for (int i = 0; i < samples; ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample (c, i, fn (i));
            int target = track;
            CHECK (st.placeRenderedClip (target, "toma", b, at, {}).isEmpty());
        }
        int id (int t) const { return st.getTrack (t).id; }
        const std::vector<studio::TrackClip>& clips (int t) const { return st.getTrack (t).clips; }
        int uid (int t, int k) const { return clips (t)[static_cast<size_t> (k)].uid; }
        std::vector<std::string> names() const
        {
            std::vector<std::string> list;
            for (int i = 0; i < st.getNumTracks(); ++i)
                list.push_back (st.getTrack (i).name.toStdString());
            return list;
        }
        std::vector<float> mix()
        {
            const auto file = folder.getChildFile ("mezcla.wav");
            file.deleteFile();
            Engine::ExportOptions options;
            options.bitDepth = 32;
            CHECK (st.exportMix (file, {}, options, nullptr).isEmpty());
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            if (reader == nullptr)
                return std::vector<float> (200000);
            juce::AudioBuffer<float> b (2, static_cast<int> (reader->lengthInSamples));
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            std::vector<float> out (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
            out.resize (std::max<size_t> (out.size(), 200000));
            return out;
        }
        float mixAt (int sample) { return mix()[static_cast<size_t> (sample)]; }
        std::vector<float> run (int blocks)
        {
            std::vector<float> out, l (block), r (block);
            float* outputs[2] = { l.data(), r.data() };
            for (int i = 0; i < blocks; ++i)
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                st.beginBlock (block);
                st.process (nullptr, 0, {}, outputs, 2, block);
                out.insert (out.end(), l.begin(), l.end());
            }
            return out;
        }
        void reopen()
        {
            CHECK (st.saveProject().isEmpty());
            st.closeProject();
            CHECK (st.openProject (folder).isEmpty());
        }
        int savedVersion() const { return juce::parseXML (folder.getChildFile ("project.xml"))->getIntAttribute ("version"); }
    };
}

// =========================================================================================
// Carpetas y VCA
// =========================================================================================
TEST_CASE ("Carpetas: agrupar, mover con lo de dentro, sacar, borrar y deshacer")
{
    Room r;
    for (const char* n : { "a", "b", "c", "d" })
        r.st.addTrack (n, studio::TrackSource::none, 0, false);
    const int f = r.st.addFolder ("carpeta", { 1, 3 });
    REQUIRE (f == 1);
    CHECK ((r.names() == std::vector<std::string> { "a", "carpeta", "b", "d", "c" }));
    CHECK (r.st.folderDepth (2) == 1 && r.st.folderDepth (4) == 0 && r.st.endOfFolder (f) == 4 && r.st.isParent (f));

    // Una dentro de otra; una carpeta no cabe en lo que lleva dentro
    const int outer = r.st.addFolder ("fuera", { f, 2 });          // 'b' ya va dentro de la carpeta: no se saca de ella
    REQUIRE (outer == 1);
    CHECK ((r.names() == std::vector<std::string> { "a", "fuera", "carpeta", "b", "d", "c" }));
    CHECK (r.st.folderDepth (3) == 2);
    CHECK (! r.st.canSetTrackFolder (1, r.id (2)) && ! r.st.canSetTrackFolder (1, r.id (1)) && ! r.st.canSetTrackFolder (0, r.id (3)));

    r.st.getTrack (1).controls->viewCollapsed.store (true);
    CHECK (r.st.isInClosedFolder (3) && r.st.isInClosedFolder (2) && ! r.st.isInClosedFolder (1) && ! r.st.isInClosedFolder (5));

    // Mover la de fuera al final se lleva todo
    r.st.moveTrack (1, 5);
    CHECK ((r.names() == std::vector<std::string> { "a", "c", "fuera", "carpeta", "b", "d" }));
    CHECK (r.st.undo());
    CHECK ((r.names() == std::vector<std::string> { "a", "fuera", "carpeta", "b", "d", "c" }));

    CHECK (r.st.setTrackFolder (4, 0));                             // 'd', fuera del todo
    CHECK ((r.names() == std::vector<std::string> { "a", "fuera", "carpeta", "b", "d", "c" }) && r.st.folderDepth (4) == 0);
    CHECK (r.st.setTrackFolder (0, r.id (2)));
    CHECK ((r.names() == std::vector<std::string> { "fuera", "carpeta", "b", "a", "d", "c" }));

    r.reopen();
    CHECK (r.savedVersion() == 7);
    CHECK ((r.names() == std::vector<std::string> { "fuera", "carpeta", "b", "a", "d", "c" }) && r.st.folderDepth (3) == 2 && r.st.folderDepth (4) == 0);
    CHECK (r.st.getTrack (0).controls->viewCollapsed.load());

    // Borrar una carpeta no borra sus pistas: pasan a la de fuera
    r.st.removeTrack (1);
    CHECK ((r.names() == std::vector<std::string> { "fuera", "b", "a", "d", "c" }) && r.st.folderDepth (1) == 1);
}

TEST_CASE ("Carpetas: su volumen, silencio y solo valen para lo de dentro, y los VCA se suman")
{
    Room r;
    r.addConstant ("a", 0.1f);
    r.addConstant ("b", 0.2f);
    r.addConstant ("c", 0.4f);
    const int f = r.st.addFolder ("carpeta", { 0, 1 });              // carpeta, a, b, c
    REQUIRE (f == 0);
    const int v = r.st.addVca ("vca", { 2, 3 });
    REQUIRE (v == 4);
    CHECK (near (r.mixAt (1000), 0.7f));
    r.st.getControls (f).volume.store (0.5f);
    CHECK (near (r.mixAt (1000), 0.55f));
    r.st.getControls (v).volume.store (0.5f);
    CHECK (near (r.mixAt (1000), 0.05f + 0.05f + 0.2f));
    CHECK (near (r.st.getControlGain (2), 0.25f));
    r.st.getControls (v).mute.store (true);
    CHECK (near (r.mixAt (1000), 0.05f));
    r.st.getControls (v).mute.store (false);
    r.st.getControls (f).solo.store (true);
    CHECK (near (r.mixAt (1000), 0.1f));
    r.st.getControls (f).solo.store (false);

    // Un VCA dentro de otro, sin círculos; y la carpeta también puede seguir a uno
    const int top = r.st.addVca ("todo", { v, f });
    REQUIRE (top == 5);
    CHECK (! r.st.canSetTrackVca (top, r.id (v)) && ! r.st.canSetTrackVca (v, r.id (v)) && ! r.st.canSetTrackVca (1, r.id (0)));
    r.st.getControls (top).volume.store (0.5f);
    CHECK (near (r.mixAt (1000), 0.15f));                            // una sola vez, aunque a 'b' le llegue por dos caminos

    // La curva de un VCA mueve a sus pistas
    r.st.getControls (top).volume.store (1.0f);
    CHECK (r.st.setAutomationPoints (v, volumeId, { { 0, 0.5f }, { 20000, 0.5f }, { 20001, 1.0f } }, "curva"));
    const auto m = r.mix();
    CHECK (near (m[1000], 0.3f) && near (m[30000], 0.05f + 0.1f + 0.4f, 1.0e-3f));
    CHECK (r.st.getAutomatable (v).size() == 2);

    r.reopen();
    CHECK (near (r.mixAt (1000), 0.3f));
    // Quitarlo deja a las pistas con el de encima
    r.st.removeTrack (v);
    CHECK (r.st.getTrack (2).vca == r.id (4) && near (r.mixAt (1000), 0.05f + 0.1f + 0.4f));
    // Por separado: una carpeta es lo que lleva dentro
    juce::Array<juce::File> files;
    CHECK (r.st.exportStems (r.folder.getChildFile ("p"), {}, false, &files, { { "Carpeta", { 0 } } }).isEmpty());
    CHECK (files.size() == 1);
}

TEST_CASE ("Carpetas: un bus también puede llevar pistas dentro, y salen por él")
{
    Room r;
    r.addConstant ("a", 0.1f);
    r.addConstant ("b", 0.2f);
    const int bus = r.st.addBus ("grupo");
    r.st.getControls (bus).volume.store (0.5f);
    CHECK (r.st.setTrackFolder (0, r.id (bus)));
    CHECK ((r.names() == std::vector<std::string> { "b", "grupo", "a" }));
    CHECK (r.st.getTrack (2).outputBus == r.id (1) && near (r.mixAt (1000), 0.25f));      // el bus suma, no manda dos veces
    CHECK (r.st.setTrackFolder (2, 0));
    CHECK (r.st.getTrack (2).outputBus == 0 && near (r.mixAt (1000), 0.3f));
    CHECK (r.st.clipsLocked (r.st.addFolder ("x")).isNotEmpty() && r.st.clipsLocked (r.st.addVca ("y")).isNotEmpty());
}

TEST_CASE ("Proyecto: carpetas en círculo o que no existen no rompen nada")
{
    Room r;
    r.addConstant ("a", 0.1f);
    r.st.addFolder ("f", { 0 });
    r.st.addFolder ("g", {});
    CHECK (r.st.saveProject().isEmpty());
    r.st.closeProject();
    const auto file = r.folder.getChildFile ("project.xml");
    auto xml = juce::parseXML (file);
    REQUIRE (xml != nullptr);
    auto* f = xml->getChildByAttribute ("name", "f");
    auto* g = xml->getChildByAttribute ("name", "g");
    f->setAttribute ("folder", g->getIntAttribute ("id"));
    g->setAttribute ("folder", f->getIntAttribute ("id"));
    f->setAttribute ("vca", 999);
    xml->getChildByAttribute ("name", "a")->setAttribute ("vca", g->getIntAttribute ("id"));
    CHECK (xml->writeTo (file));
    CHECK (r.st.openProject (r.folder).isEmpty());
    CHECK (r.st.getNumTracks() == 3 && near (r.mixAt (1000), 0.1f));
}

// =========================================================================================
// Grupos
// =========================================================================================
TEST_CASE ("Grupos: el volumen guarda la diferencia, y todo se deshace de una vez")
{
    Room r;
    for (const char* n : { "a", "b", "c" })
        r.st.addTrack (n, studio::TrackSource::none, 0, false);
    r.st.getControls (0).volume.store (0.5f);
    r.st.getControls (1).volume.store (0.25f);
    r.st.getControls (2).volume.store (0.7f);
    const int g = r.st.createGroup ("voces", { 0, 1 });
    REQUIRE (g != 0);
    r.st.beginControlGesture (0, volumeId);
    for (const float v : { 0.6f, 0.0f, 1.0f })                       // pasa por el fondo y vuelve: la diferencia no se pierde
        r.st.moveControl (0, volumeId, v);
    r.st.endControlGesture (0, volumeId);
    CHECK (near (r.st.getControls (0).volume.load(), 1.0f) && near (r.st.getControls (1).volume.load(), 0.5f) && near (r.st.getControls (2).volume.load(), 0.7f));
    CHECK (r.st.undo());
    CHECK (near (r.st.getControls (0).volume.load(), 0.5f) && near (r.st.getControls (1).volume.load(), 0.25f));

    r.st.moveControl (1, muteId, 1.0f);
    CHECK (r.st.getControls (0).mute.load() && ! r.st.getControls (2).mute.load());
    r.st.setSolo (0, true);
    CHECK (r.st.getControls (1).solo.load());
    r.st.setGroupsActive (false);
    r.st.moveControl (1, muteId, 0.0f);
    CHECK (r.st.getControls (0).mute.load());
    r.st.setGroupsActive (true);

    auto edited = *r.st.findGroup (g);
    edited.linkMix = false;
    r.st.setGroup (edited);
    r.st.moveControl (0, muteId, 0.0f);
    r.st.moveControl (0, muteId, 1.0f);
    CHECK (! r.st.getControls (1).mute.load());
    r.reopen();
    REQUIRE (r.st.getGroups().size() == 1);
    CHECK (r.st.getGroups()[0].name == "voces" && ! r.st.getGroups()[0].linkMix && r.st.getTrack (1).group == r.st.getGroups()[0].id && r.st.getTrack (2).group == 0);
    r.st.removeTrack (0);
    r.st.setTrackGroup (0, 0);
    CHECK (r.st.getGroups().empty());                               // sin pistas, no queda grupo
}

TEST_CASE ("Grupos: escribir automatización guarda una curva por pista y un solo paso de deshacer")
{
    Room r;
    r.addConstant ("a", 0.1f, 480000);
    r.addConstant ("b", 0.1f, 480000);
    r.st.getControls (1).volume.store (0.5f);
    r.st.createGroup ({}, { 0, 1 });
    r.st.setAutomationWrite (true);
    r.st.play();
    r.run (4);
    r.st.beginControlGesture (0, volumeId);
    for (int i = 0; i < 20; ++i)
    {
        r.st.moveControl (0, volumeId, 1.0f - 0.04f * static_cast<float> (i));
        r.run (4);
    }
    r.st.endControlGesture (0, volumeId);
    r.st.stop();
    r.run (2);
    CHECK (r.st.findAutomation (0, volumeId) != nullptr && r.st.findAutomation (1, volumeId) != nullptr);
    CHECK (near (r.st.findAutomation (1, volumeId)->points.back().value, 0.5f * r.st.findAutomation (0, volumeId)->points.back().value, 0.02f));
    CHECK (r.st.undo());
    CHECK (r.st.findAutomation (0, volumeId) == nullptr && r.st.findAutomation (1, volumeId) == nullptr);
    CHECK (near (r.st.getControls (0).volume.load(), 1.0f) && near (r.st.getControls (1).volume.load(), 0.5f));
}

// =========================================================================================
// Varias tomas y ripple
// =========================================================================================
TEST_CASE ("Varias tomas: mover, copiar, dividir, agrupar y deshacer conservan cuál es cuál")
{
    Room r;
    const auto one = [] (int) { return 0.1f; };
    const int a = r.add ("a", 10000, one), b = r.add ("b", 10000, one);
    r.put (a, 5000, one, 20000);
    r.put (b, 5000, one, 30000);
    const std::vector<int> two { r.uid (a, 0), r.uid (b, 1) };
    CHECK (two[0] != two[1] && two[0] > 0);
    CHECK (r.st.moveClips (two, 1000, 0));
    CHECK (r.st.findClip (two[0]).track == a && r.clips (a)[static_cast<size_t> (r.st.findClip (two[0]).clip)].start == 1000);
    CHECK (r.clips (b)[static_cast<size_t> (r.st.findClip (two[1]).clip)].start == 31000);
    CHECK (r.st.undo());
    CHECK (r.clips (a)[static_cast<size_t> (r.st.findClip (two[0]).clip)].start == 0);
    // Hacia atrás se para cuando la primera toca el principio, y siguen a la misma distancia
    CHECK (! r.st.moveClips (two, -500, 0));
    CHECK (! r.st.canMoveClips (two, 1) && ! r.st.canMoveClips (two, -1));
    CHECK (r.st.moveClips ({ two[0] }, 0, 1) && r.st.findClip (two[0]).track == b);
    CHECK (r.st.undo());

    CHECK (r.st.groupClips (two));
    CHECK (r.st.withGroups ({ two[0] }).size() == 2);
    // Copiar un grupo hace otro grupo, y pegar tomas sueltas no borra lo que hay entre ellas
    const auto board = r.st.copyClips (two);
    CHECK (board.length == 35000 && board.tracks.size() == 2);
    CHECK (r.st.paste (board, a, 100000, "pegar"));
    CHECK (r.clips (a).size() == 3 && r.clips (b).size() == 3);
    CHECK (r.clips (a)[2].start == 100000 && r.clips (b)[2].start == 130000);
    CHECK (r.clips (a)[2].group == r.clips (b)[2].group && r.clips (a)[2].group != r.clips (a)[0].group && r.clips (a)[2].uid != two[0]);
    CHECK (r.st.withGroups ({ r.uid (a, 2) }).size() == 2);
    r.reopen();
    CHECK (r.savedVersion() == 7);
    CHECK (r.st.withGroups ({ r.uid (a, 2) }).size() == 2);

    // Al dividir un grupo, cada lado queda por su cuenta
    const std::vector<int> copies = r.st.withGroups ({ r.uid (a, 2) });
    CHECK (r.st.splitClips (copies, 104000) == 1);
    const auto left = r.st.withGroups ({ copies[0] });
    CHECK (left.size() == 1);
    CHECK (r.st.ungroupClips (r.st.withGroups ({ r.uid (a, 0) })));
    CHECK (r.clips (a)[0].group == 0 && r.clips (b)[1].group == 0);
    CHECK (r.st.changeClipsGain ({ r.uid (a, 0), r.uid (b, 0) }, -6.0f));
    CHECK (near (r.clips (b)[0].gainDb, -6.0f));
    CHECK (r.st.deleteClips ({ r.uid (a, 0), r.uid (b, 0) }) && r.st.undo());
}

TEST_CASE ("Ripple: borrar, mover, recortar y pegar arrastran lo de después")
{
    Room r;
    const auto one = [] (int) { return 0.1f; };
    const int a = r.add ("a", 10000, one), b = r.add ("b", 10000, one, 15000);
    r.put (a, 10000, one, 10000);
    r.put (a, 10000, one, 40000);
    r.st.addMarker (45000, "m");
    CHECK (r.st.setAutomationPoints (a, volumeId, { { 41000, 1.0f }, { 45000, 0.5f } }, "x"));

    CHECK (r.st.deleteClips ({ r.uid (a, 1) }, Ripple::track));
    CHECK (r.clips (a).size() == 2 && r.clips (a)[1].start == 30000 && r.clips (b)[0].start == 15000);
    CHECK (r.st.findAutomation (a, volumeId)->points.back().position == 35000 && r.st.getMarkers()[0].position == 45000);
    CHECK (r.st.undo());
    CHECK (r.st.deleteClips ({ r.uid (a, 0) }, Ripple::all));
    CHECK (r.clips (a)[0].start == 0 && r.clips (a)[1].start == 30000 && r.clips (b)[0].start == 5000 && r.st.getMarkers()[0].position == 35000);
    CHECK (r.st.undo());

    CHECK (r.st.moveClips ({ r.uid (a, 1) }, 5000, 0, Ripple::track));
    CHECK (r.st.findClip (r.uid (a, 0)).clip == 0);
    std::vector<std::int64_t> starts;
    for (const auto& c : r.clips (a))
        starts.push_back (c.start);
    std::sort (starts.begin(), starts.end());
    CHECK ((starts == std::vector<std::int64_t> { 0, 15000, 45000 }));
    CHECK (r.st.undo());

    // Recortar por delante: el principio se queda en su sitio y lo de después se acerca
    auto trimmed = studio::trimStart (r.clips (a)[1], 13000);
    r.st.rippleTrim (a, 1, trimmed, Ripple::track, "recortar");
    CHECK (r.clips (a)[1].start == 10000 && r.clips (a)[1].offset == 3000 && r.clips (a)[1].length == 7000 && r.clips (a)[2].start == 37000);
    CHECK (r.st.undo());

    const auto board = r.st.copyClip (a, 0);
    CHECK (r.st.ripplePaste (board, a, 10000, Ripple::track, "pegar"));
    starts.clear();
    for (const auto& c : r.clips (a))
        starts.push_back (c.start);
    std::sort (starts.begin(), starts.end());
    CHECK ((starts == std::vector<std::int64_t> { 0, 10000, 20000, 50000 }) && r.clips (b)[0].start == 15000);
    CHECK (r.st.undo());
    CHECK (r.st.rippleErase (a, a, 5000, 15000, Ripple::track, "quitar"));
    CHECK (r.clips (b)[0].start == 15000);
    std::int64_t end = 0;
    for (const auto& c : r.clips (a))
        end = std::max (end, c.end());
    CHECK (end == 40000);
}

// =========================================================================================
// Carriles
// =========================================================================================
TEST_CASE ("Carriles: elegir trozos, escuchar uno entero, guardar y volver a abrir")
{
    Room r;
    const int a = r.addConstant ("a", 0.1f);
    r.put (a, 48000, [] (int) { return 0.2f; }, 0);
    r.put (a, 48000, [] (int) { return 0.4f; }, 0);
    const auto before = r.mix();
    CHECK (r.st.createTakeLanes (a) && ! r.st.createTakeLanes (a));
    CHECK (r.mix() == before);                                      // repartir no cambia lo que suena
    const auto& lanes = r.st.getTrack (a).lanes;
    REQUIRE (lanes.size() == 3);
    CHECK (r.st.useTakeLane (a, lanes[0].id, 10000, 20000) && r.st.useTakeLane (a, lanes[1].id, 20000, 30000));
    auto m = r.mix();
    CHECK (near (m[5000], 0.4f) && near (m[15000], 0.1f) && near (m[25000], 0.2f) && near (m[40000], 0.4f));
    for (int i = 9000; i < 31000; ++i)
        CHECK (m[static_cast<size_t> (i)] > 0.09f);                  // en los cruces no hay hueco
    r.st.auditionTakeLane (a, lanes[1].id);
    CHECK (r.st.getAuditionedLane (a) == lanes[1].id && near (r.mixAt (5000), 0.2f));
    r.st.auditionTakeLane (a, 0);
    CHECK (r.mix() == m);

    CHECK (r.st.keepAsTakeLane (a));
    r.st.renameTakeLane (a, lanes[3].id, "buena");
    r.reopen();
    CHECK (r.savedVersion() == 7);
    REQUIRE (r.st.getTrack (a).lanes.size() == 4);
    CHECK (r.st.getTrack (a).lanes[3].name == "buena" && r.st.getTrack (a).controls->viewLanes.load());
    CHECK (r.mix() == m);
    // Quitar tiempo de la canción mueve también los carriles
    CHECK (r.st.removeTime (0, 5000));
    CHECK (r.st.useTakeLane (a, r.st.getTrack (a).lanes[0].id, 0, 1000) && near (r.mixAt (500), 0.1f));
    CHECK (r.st.undo() && r.st.undo());
    CHECK (r.st.removeTakeLane (a, r.st.getTrack (a).lanes[0].id) && r.st.getTrack (a).lanes.size() == 3);
    CHECK (r.st.removeTakeLanes (a) && r.mix() == m);
}

TEST_CASE ("Carriles: en un grupo de edición, elegir en una pista elige en todas")
{
    Room r;
    std::vector<int> drums;
    for (const char* n : { "bombo", "caja" })
    {
        const int t = r.addConstant (n, 0.1f);
        r.put (t, 48000, [] (int) { return 0.3f; }, 0);
        CHECK (r.st.createTakeLanes (t));
        drums.push_back (t);
    }
    r.st.createGroup ("batería", drums);
    CHECK (r.st.useTakeLane (0, r.st.getTrack (0).lanes[0].id, 10000, 20000));
    const auto m = r.mix();
    CHECK (near (m[5000], 0.6f) && near (m[15000], 0.2f));
    CHECK (r.st.undo() && near (r.mixAt (15000), 0.6f));            // y se deshace en las dos a la vez
}

TEST_CASE ("Carriles: al cambiar el tempo se estiran como lo que suena, y se puede seguir eligiendo")
{
    Room r;
    const int a = r.addConstant ("a", 0.1f);
    r.put (a, 48000, [] (int) { return 0.3f; }, 0);
    CHECK (r.st.createTakeLanes (a));
    const studio::TempoMap half (r.st.getTempoMap().getInitialBpm() / 2.0, 4, {});
    Engine::TempoAudioPlan plan;
    CHECK (r.st.planTempoAudio (half, plan).isEmpty());
    CHECK (plan.placements.size() == 4 && plan.renders.size() == 2);  // dos tomas, en la pista y en su carril
    CHECK (Engine::renderTempoAudio (plan, {}).isEmpty());
    CHECK (r.st.setTempoMap (half, "tempo", std::move (plan)).isEmpty());
    CHECK (r.clips (a)[0].length == 96000 && r.st.getTrack (a).lanes[0].clips[0].length == 96000);
    CHECK (r.st.useTakeLane (a, r.st.getTrack (a).lanes[0].id, 40000, 60000));
    CHECK (near (r.mixAt (50000), 0.1f, 0.02f) && near (r.mixAt (30000), 0.3f, 0.03f));
}

// =========================================================================================
// Pedales de una toma
// =========================================================================================
namespace
{
    fx::ChainSlot* pedal (fx::EffectChain& chain, const char* type)
    {
        chain.insert (chain.size(), fx::createBuiltinSlot (juce::String (type)));
        return chain.getSlot (chain.size() - 1);
    }
}

TEST_CASE ("Pedales de una toma: solo suenan en ella, en su sitio, y la cola sigue")
{
    Room r;
    const int a = r.add ("a", 10000, [] (int i) { return i == 100 ? 0.5f : 0.0f; });
    r.put (a, 10000, [] (int i) { return i == 100 ? 0.5f : 0.0f; }, 20000);
    auto* chain = r.st.createClipChain (a, 0);
    REQUIRE (chain != nullptr && r.st.getClipChain (a, 1) == nullptr);
    auto* limiter = pedal (*chain, "limiter");                       // con retardo: tiene que salir en su muestra
    juce::ignoreUnused (limiter);
    REQUIRE (chain->latencySamples() > 0);
    r.st.clipChainChanged();
    auto m = r.mix();
    CHECK (m[100] > 0.4f && near (m[20100], 0.5f));

    auto* delay = pedal (*chain, "delay");
    delay->setAutomatable (delay->automatableIndex ("time"), 400.0f);
    delay->setAutomatable (delay->automatableIndex ("mix"), 1.0f);
    r.st.clipChainChanged();
    m = r.mix();
    CHECK (std::abs (m[100 + 19200]) > 0.05f);                       // el eco cae cuando la toma ya ha acabado
    CHECK (near (m[20100], 0.5f, 0.02f));
    const auto offline = m;

    // En directo, igual que al exportar (salvo el fundido de arranque)
    r.st.locate (0);
    r.run (2);
    r.st.play();
    const auto live = r.run (80);
    float worst = 0.0f;
    for (size_t i = 1000; i < live.size(); ++i)
        worst = std::max (worst, std::abs (live[i] - offline[i]));
    CHECK (worst < 1.0e-3f);
    r.st.stop();
    r.run (4);

    r.reopen();
    CHECK (r.savedVersion() == 7);
    REQUIRE (r.st.getClipChain (a, 0) != nullptr && r.st.getClipChain (a, 0)->size() == 2);
    CHECK (r.mix() == offline);
    CHECK (r.st.removeClipChain (a, 0) && near (r.mixAt (100), 0.5f));
    CHECK (r.st.undo() && r.mix() == offline);
}

TEST_CASE ("Pedales de una toma: partirla los comparte; copiarla o llevarla a otra pista, no")
{
    Room r;
    const int a = r.addConstant ("a", 0.1f), b = r.addConstant ("b", 0.0f);
    auto* gain = pedal (*r.st.createClipChain (a, 0), "utility");
    r.st.clipChainChanged();
    const auto set = [] (fx::ChainSlot* slot, float db) { slot->setAutomatable (slot->automatableIndex ("gain"), db); };
    set (gain, 6.0206f);
    CHECK (near (r.mixAt (1000), 0.2f, 1.0e-3f));
    CHECK (r.st.splitClip (a, 0, 24000));
    CHECK (r.st.sharesClipChain (a, 0) && r.st.getClipChain (a, 0) == r.st.getClipChain (a, 1));
    auto m = r.mix();
    CHECK (near (m[1000], 0.2f, 1.0e-3f) && near (m[23999], 0.2f, 1.0e-3f) && near (m[24001], 0.2f, 1.0e-3f) && near (m[40000], 0.2f, 1.0e-3f));

    CHECK (r.st.moveClipToTrack (a, 1, b, 24000));
    const auto at = static_cast<int> (r.clips (b).size()) - 1;
    REQUIRE (r.st.getClipChain (b, at) != nullptr);
    CHECK (r.st.getClipChain (b, at) != r.st.getClipChain (a, 0));
    set (r.st.getClipChain (b, at)->getSlot (0), 0.0f);
    m = r.mix();
    CHECK (near (m[1000], 0.2f, 1.0e-3f) && near (m[40000], 0.1f, 1.0e-3f));

    CHECK (r.st.paste (r.st.copyClips ({ r.uid (a, 0) }), a, 100000, "pegar"));
    CHECK (r.st.getClipChain (a, 1) != nullptr && r.st.getClipChain (a, 1) != r.st.getClipChain (a, 0));
    CHECK (r.st.splitClip (a, 0, 12000) && r.st.separateClipChain (a, 0) && ! r.st.sharesClipChain (a, 0));
    // Congelada, suena igual (los pedales de la toma van dentro)
    m = r.mix();
    Engine::FrozenRender frozen;
    CHECK (r.st.renderFrozen (a, {}, frozen).isEmpty() && r.st.applyFrozen (frozen).isEmpty());
    const auto f = r.mix();
    float worst = 0.0f;
    for (size_t i = 0; i < 150000; ++i)
        worst = std::max (worst, std::abs (f[i] - m[i]));
    CHECK (worst < 1.0e-4f);
}

TEST_CASE ("Pedales de una toma: saltar y dar vueltas al bucle no chasquea ni deja colas de otro sitio")
{
    Room r;
    const int a = r.add ("a", 96000, [] (int i) { return 0.4f * static_cast<float> (std::sin (0.02 * i)); });
    pedal (*r.st.createClipChain (a, 0), "utility");
    r.st.clipChainChanged();
    r.st.setLoopRange (10007, 21013);
    r.st.setLoopEnabled (true);
    r.st.locate (10007);
    r.run (2);
    r.st.play();
    auto out = r.run (60);
    r.st.locate (15555);
    const auto more = r.run (20);
    out.insert (out.end(), more.begin(), more.end());
    r.st.stop();
    const auto end = r.run (6);
    out.insert (out.end(), end.begin(), end.end());
    float step = 0.0f;
    for (size_t i = 1; i < out.size(); ++i)
        step = std::max (step, std::abs (out[i] - out[i - 1]));
    CHECK (step < 0.03f);                                            // la onda sola da pasos de 0,008
    for (size_t i = out.size() - 1000; i < out.size(); ++i)
        CHECK (std::abs (out[i]) < 1.0e-6f);
}

TEST_CASE ("Editar mientras suena, desde otro hilo: carpetas, carriles y pedales de toma")
{
    Room r;
    const int a = r.addConstant ("a", 0.05f, 96000);
    r.put (a, 96000, [] (int) { return 0.05f; }, 0);
    r.addConstant ("b", 0.05f, 96000);
    CHECK (r.st.createTakeLanes (a));
    std::atomic<bool> stop { false };
    std::thread audio ([&]
    {
        while (! stop.load())
        {
            r.run (1);
            std::this_thread::sleep_for (std::chrono::microseconds (100));
        }
    });
    r.st.setLoopRange (0, 90000);
    r.st.setLoopEnabled (true);
    r.st.play();
    const int id = r.id (0);
    for (int i = 0; i < 40; ++i)
    {
        const int t = r.st.trackIndexForId (id);
        CHECK (r.st.useTakeLane (t, r.st.getTrack (t).lanes[static_cast<size_t> (i % 2)].id, 1000 * i, 1000 * i + 9000));
        if (auto* chain = r.st.createClipChain (t, 0); chain != nullptr && chain->size() == 0)
        {
            pedal (*chain, "reverb");
            r.st.clipChainChanged();
        }
        if (i % 5 == 0)
            CHECK (r.st.addFolder ({}, { t }) >= 0);
        if (i % 5 == 3)
            CHECK (r.st.undo());
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
    }
    r.st.stop();
    stop.store (true);
    audio.join();
    CHECK (r.st.getNumTracks() >= 2);
}

TEST_CASE ("Compartir: el zip lleva también las tomas de los carriles que no suenan")
{
    Room r;
    const int t = r.addConstant ("Voz", 0.2f);
    r.put (t, 48000, [] (int) { return 0.4f; }, 0);
    REQUIRE (r.st.createTakeLanes (t));
    REQUIRE (r.st.getTrack (t).lanes.size() == 2);
    // La primera pasada ya solo está en su carril
    REQUIRE (r.st.deleteClips ({ r.uid (t, 0) }));
    REQUIRE (r.st.saveProject().isEmpty());

    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-pruebas-carriles").getNonexistentSibling();
    REQUIRE (root.createDirectory().wasOk());
    const auto zip = root.getChildFile ("voz.zip");
    studio::PackageReport report;
    REQUIRE (studio::packProject (r.folder, zip, {}, {}, report).isEmpty());
    CHECK (report.missing.isEmpty());
    juce::File opened;
    REQUIRE (studio::unpackProject (zip, root, {}, opened).isEmpty());
    {
        Engine other;
        other.prepare (rate, block, 0, 0);
        CHECK (other.openProject (opened).isEmpty());
        REQUIRE (other.getNumTracks() == 1 && other.getTrack (0).lanes.size() == 2);
        for (const auto& lane : other.getTrack (0).lanes)
            CHECK (lane.clips.size() == 1 && lane.missing.empty());
        other.closeProject();
    }
    root.deleteRecursively();
}

TEST_CASE ("Carpetas y VCA: no tienen salida, envíos ni tomas")
{
    Room r;
    const int bus = r.st.addBus ("Reverb");
    const int busId = r.id (bus);
    const int folder = r.st.addFolder ("Voces");
    const int folderId = r.id (folder);
    CHECK (! r.st.setTrackOutput (folder, busId));
    CHECK (r.st.addSend (folder, busId) < 0);
    CHECK (r.st.clipsLocked (r.st.trackIndexForId (folderId)).isNotEmpty());
    const int vca = r.st.addVca ("Mando");
    CHECK (! r.st.setTrackOutput (vca, busId) && r.st.addSend (vca, busId) < 0);
}

TEST_CASE ("Deshacer: lo mismo a varias pistas es un solo paso")
{
    Room r;
    const int a = r.addConstant ("A", 0.1f), b = r.addConstant ("B", 0.1f);
    const int vca = r.st.addVca ("Mando");
    const int id = r.id (vca);
    r.st.asOneUndo ([&] { r.st.setTrackVca (a, id); r.st.setTrackVca (b, id); });
    REQUIRE (r.st.getTrack (a).vca == id && r.st.getTrack (b).vca == id);
    CHECK (r.st.undo());
    CHECK (r.st.getTrack (a).vca == 0 && r.st.getTrack (b).vca == 0);
    CHECK (r.st.redo() && r.st.getTrack (a).vca == id && r.st.getTrack (b).vca == id);
    // Sin cambios no se lleva pasos de antes
    CHECK (r.st.undo());
    r.st.asOneUndo ([] {});
    CHECK (r.st.canUndo() && r.st.getUndoDescription() == juce::String::fromUTF8 ("Crear VCA"));
}

TEST_CASE ("Arrastrar pistas: antes o después de otra, en su carpeta, con lo que llevan dentro")
{
    Room r;
    for (const char* n : { "A", "B", "C", "D" })
        r.addConstant (n, 0.1f);
    const auto at = [&r] (const char* name)
    {
        for (int i = 0; i < r.st.getNumTracks(); ++i)
            if (r.st.getTrack (i).name == name)
                return i;
        return -1;
    };
    using Names = std::vector<std::string>;
    CHECK (r.st.placeTrack (at ("D"), at ("A"), false) && (r.names() == Names { "D", "A", "B", "C" }));
    CHECK (r.st.placeTrack (at ("D"), at ("B"), true) && (r.names() == Names { "A", "B", "D", "C" }));
    CHECK (! r.st.placeTrack (at ("D"), at ("B"), true) && ! r.st.placeTrack (at ("D"), at ("C"), false) && ! r.st.placeTrack (at ("D"), at ("D"), true));
    CHECK (r.st.undo() && (r.names() == Names { "D", "A", "B", "C" }));
    CHECK (r.st.undo() && (r.names() == Names { "A", "B", "C", "D" }));

    // Un bus que hace de carpeta: entrar al lado de una de dentro la manda por él; salir, al máster. Cada cosa, un solo paso
    const int bus = r.st.addBus ("Grupo");
    const int busId = r.id (bus);
    CHECK (r.st.setTrackFolder (at ("A"), busId));
    REQUIRE ((r.names() == Names { "B", "C", "D", "Grupo", "A" }));
    CHECK (r.st.placeTrack (at ("C"), at ("A"), false) && (r.names() == Names { "B", "D", "Grupo", "C", "A" }));
    CHECK (r.st.getTrack (at ("C")).folder == busId && r.st.getTrack (at ("C")).outputBus == busId);
    CHECK (r.st.placeTrack (at ("Grupo"), at ("B"), false) && (r.names() == Names { "Grupo", "C", "A", "B", "D" }));
    CHECK (! r.st.placeTrack (at ("Grupo"), at ("C"), true));
    CHECK (r.st.placeTrack (at ("C"), at ("D"), true) && (r.names() == Names { "Grupo", "A", "B", "D", "C" }));
    CHECK (r.st.getTrack (at ("C")).folder == 0 && r.st.getTrack (at ("C")).outputBus == 0);
    CHECK (r.st.undo() && (r.names() == Names { "Grupo", "C", "A", "B", "D" }) && r.st.getTrack (at ("C")).outputBus == busId);
}

TEST_CASE ("Arrastrar pedales: ordenar, copiar con sus mandos a otra pista o al máster, y deshacer")
{
    Room r;
    const int a = r.addConstant ("A", 0.1f), b = r.addConstant ("B", 0.1f);
    auto& from = r.st.getChain (a);
    for (const char* id : { "treble", "delay", "sidechain" })
        from.insert (from.size(), fx::createBuiltinSlot (juce::String (id)));
    REQUIRE (from.size() == 3);
    const auto uid = [&from] (int i) { return from.getSlot (i)->getUid(); };
    const int first = uid (0), second = uid (1), key = uid (2);
    CHECK (r.st.dropPedal (a, first, a, 2) && uid (0) == second && uid (1) == first);
    CHECK (! r.st.dropPedal (a, first, a, 1) && ! r.st.dropPedal (a, first, a, 2) && ! r.st.dropPedal (a, 999, a, 0));
    CHECK (r.st.undo() && uid (0) == first);

    from.getSlot (1)->setAutomatable (0, 321.0f);
    from.getSlot (1)->setBypassed (true);
    from.getSlot (2)->setKeyTrack (r.id (b));
    auto& to = r.st.getChain (b);
    CHECK (r.st.dropPedal (a, second, b) && to.size() == 1 && from.size() == 3);
    CHECK (near (to.getSlot (0)->getAutomatable (0), 321.0f, 0.5f) && to.getSlot (0)->isBypassed() && to.getSlot (0) != from.getSlot (1));
    CHECK (r.st.dropPedal (a, first, b, 0) && to.size() == 2 && to.getSlot (1)->getName() == from.getSlot (1)->getName());
    // El sidechain que sigue a B no puede ir a B siguiéndose a sí misma
    CHECK (r.st.dropPedal (a, key, b) && to.size() == 3 && to.getSlot (2)->getKeyTrack() <= 0);
    CHECK (r.st.dropPedal (a, key, Engine::masterIndex) && r.st.getMasterChain().size() == 1 && r.st.getMasterChain().getSlot (0)->getKeyTrack() <= 0);
    CHECK (r.st.undo() && r.st.getMasterChain().size() == 0 && r.st.undo() && to.size() == 2);
    const int folder = r.st.addFolder ("Carpeta");
    CHECK (! r.st.dropPedal (r.st.trackIndexForId (r.id (0)), first, folder));
}

namespace
{
    /** Instrumento de pega con un ajuste, para ver cuál suena y si se vuelve a cargar. */
    class TaggedInstrument final : public instruments::Instrument
    {
    public:
        explicit TaggedInstrument (juce::String t) : tag (std::move (t)) { ++alive; }
        ~TaggedInstrument() override { --alive; }
        Kind kind() const noexcept override { return Kind::plugin; }
        void prepare (double, int) override {}
        juce::String name() const override { return tag; }
        void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer&) noexcept override { out.clear(); }
        juce::MemoryBlock saveState() override { return { tag.toRawUTF8(), tag.getNumBytesAsUTF8() }; }
        void restoreState (const juce::MemoryBlock& m) override { tag = m.toString(); }
        juce::String tag;
        static inline int alive = 0;
    };
}

TEST_CASE ("Deshacer el cambio de instrumento: vuelve el de antes con sus ajustes, también si se había descargado")
{
    Room r;
    int loads = 0;
    r.st.setInstrumentLoader ([&loads] (const studio::InstrumentRef& ref, double, int, std::function<void (std::unique_ptr<instruments::Instrument>, const juce::String&)> done) { ++loads; done (std::make_unique<TaggedInstrument> ("de fábrica " + ref.name), {}); });
    const int t = r.st.addTrack ("Teclas", studio::TrackSource::midi, 0, false);
    const auto tag = [&]
    {
        const auto* i = dynamic_cast<const TaggedInstrument*> (r.st.getTrackInstrument (t));
        return i != nullptr ? i->tag : juce::String ("incluido");
    };
    CHECK (tag() == "incluido");
    for (int n = 0; n < 6; ++n)
        r.st.setTrackInstrument (t, std::make_unique<TaggedInstrument> ("ajustado " + juce::String (n)), { "3", "plugin" + juce::String (n), juce::String (n), -1 }, false);
    CHECK (TaggedInstrument::alive <= 4 && loads == 0);
    for (int n = 4; n >= 0; --n)
    {
        CHECK (r.st.undo());
        CHECK (tag() == "ajustado " + juce::String (n) && r.st.getTrackInstrumentRef (t).name == juce::String (n));
    }
    // El primero se puso al crear la pista: es el mismo paso
    CHECK (loads > 0 && TaggedInstrument::alive <= 5);
    CHECK (r.st.undo() && r.st.getNumTracks() == 0 && r.st.redo() && tag() == "ajustado 0");
    CHECK (r.st.redo() && tag() == "ajustado 1");
    r.st.setTrackInstrumentChannel (t, true);
    CHECK (r.st.isDrumTrack (t) && r.st.undo() && ! r.st.isDrumTrack (t) && tag() == "ajustado 1");
    CHECK (r.st.getMissingInstruments().empty());
}
