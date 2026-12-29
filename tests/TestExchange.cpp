// Intercambio con otros programas: DAWproject y AAF.
#include "TestFramework.h"
#include "exchange/Aaf.h"
#include "exchange/DawProject.h"
#include "exchange/Song.h"
#include "plugins/Vst3Preset.h"
#include "studio/AudioClip.h"
#include "studio/StudioEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <memory>

using namespace amt;
using exchange::Track;
using exchange::Device;

namespace
{
    struct Folder
    {
        juce::File root = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("amt-exchange", "");
        Folder()  { root.createDirectory(); }
        ~Folder() { root.deleteRecursively(); }
    };

    bool near (double a, double b, double tolerance = 1.0e-4) { return std::abs (a - b) <= tolerance; }

    /** Una rampa: cada muestra dice qué momento del archivo es. */
    juce::File ramp (const juce::File& file, double seconds, int channels = 2, double rate = 48000.0)
    {
        juce::AudioBuffer<float> audio (channels, static_cast<int> (seconds * rate));
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                audio.setSample (c, i, static_cast<float> (i / rate * 0.05));
        file.getParentDirectory().createDirectory();
        studio::writeWav (file, audio, rate, true);
        return file;
    }

    struct Binary : juce::AudioProcessor { using juce::AudioProcessor::copyXmlToBinary; };
    juce::MemoryBlock vst3State (const juce::String& component, const juce::String& controller)
    {
        juce::XmlElement xml ("VST3PluginState");
        xml.createNewChildElement ("IComponent")->addTextElement (juce::MemoryBlock (component.toRawUTF8(), component.getNumBytesAsUTF8()).toBase64Encoding());
        xml.createNewChildElement ("IEditController")->addTextElement (juce::MemoryBlock (controller.toRawUTF8(), controller.getNumBytesAsUTF8()).toBase64Encoding());
        juce::MemoryBlock state;
        Binary::copyXmlToBinary (xml, state);
        return state;
    }

    const juce::String classId ("0123456789ABCDEF0011223344556677");

    exchange::Song fullSong (const juce::File& folder)
    {
        exchange::Song s;
        s.title = "Prueba";
        s.tempo = studio::TempoMap (120.0, 4, { { 3, 90.0, 3 }, { 5, 140.0, 4 } });
        s.markers = { { 0.0, "Intro" }, { 5.0, juce::String::fromUTF8 ("Estribillo ñ") } };
        s.master.volume = 0.9;
        s.master.volumeCurve = { { 0.0, 1.0, false }, { 10.0, 0.0, false } };

        Track group;
        group.id = 1; group.kind = Track::Kind::folder; group.name = "Carpeta";
        Track audio;
        audio.id = 2; audio.name = "Guitarra"; audio.folder = 1; audio.volume = 0.5; audio.pan = -0.4; audio.output = 4;
        audio.colour = juce::Colour (0xff123456);
        exchange::Clip a;
        a.name = "toma"; a.file = ramp (folder.getChildFile ("toma.wav"), 8.0);
        a.start = 1.0; a.offset = 0.5; a.length = 6.0; a.fadeIn = 0.1; a.fadeOut = 0.25; a.gainDb = -6.0;
        auto b = a;
        b.start = 8.0; b.offset = 2.0; b.length = 1.5; b.fadeIn = b.fadeOut = b.gainDb = 0.0;
        audio.clips = { a, b };
        audio.volumeCurve = { { 0.0, 0.5, false }, { 2.0, 1.0, true }, { 6.0, 0.25, false } };
        audio.panCurve = { { 1.0, -1.0, false }, { 3.0, 1.0, false } };
        audio.muteCurve = { { 0.0, 0.0, true }, { 4.0, 1.0, true } };
        audio.sends = { { 5, 0.7, true, { { 0.0, 0.0, false }, { 3.0, 0.7, false } } } };
        Device eq;
        eq.kind = Device::Kind::eq; eq.name = "EQ"; eq.bypassed = true;
        eq.values = { { "hpSlope", 1.0 }, { "hpFreq", 90.0 }, { "lowFreq", 120.0 }, { "lowGain", 2.0 }, { "b1Freq", 300.0 }, { "b1Gain", -3.0 }, { "b1Q", 2.0 },
                      { "b2Freq", 1000.0 }, { "b2Q", 1.0 }, { "b3Freq", 4000.0 }, { "b3Q", 1.0 }, { "b4Freq", 8000.0 }, { "b4Q", 1.0 }, { "highFreq", 9000.0 }, { "highGain", 1.0 }, { "output", -1.0 } };
        eq.automation["b1Gain"] = { { 0.0, -3.0, false }, { 2.0, 3.0, false } };
        Device comp;
        comp.kind = Device::Kind::compressor; comp.name = "Compresor";
        comp.values = { { "threshold", -20.0 }, { "ratio", 4.0 }, { "attack", 10.0 }, { "release", 200.0 }, { "makeup", 3.0 } };
        comp.automation["ratio"] = { { 0.0, 2.0, true }, { 1.0, 5.0, true } };
        Device plugin;
        plugin.name = "Eco"; plugin.classId = classId; plugin.state = vst3State ("componente", "controlador");
        plugin.automation["3000000001"] = { { 0.0, 0.25, false }, { 1.0, 0.75, false } };
        audio.devices = { eq, comp, plugin };

        Track midi;
        midi.id = 3; midi.kind = Track::Kind::midi; midi.name = "Piano"; midi.folder = 1;
        exchange::Clip n;
        n.name = "notas"; n.start = 2.0; n.length = 6.0;
        n.midi.notes = { { 0.0, 0.5, 60, 100 }, { 2.5, 1.0, 64, 80, { { 0.0, 0.0 }, { 0.5, 2.0 } } }, { 5.0, 0.9, 67, 127 } };
        n.midi.controls = { { 0.0, 1, 0.0, true }, { 3.0, 1, 127.0, false } };
        n.midi.length = 6.0;
        midi.clips = { n };
        Device synth;
        synth.instrument = true; synth.name = "Sinte"; synth.classId = classId.replaceSection (0, 1, "F"); synth.state = vst3State ("s", "");
        midi.devices = { synth };

        Track bus, reverb;
        bus.id = 4; bus.kind = Track::Kind::bus; bus.name = "Guitarras"; bus.volume = 0.8;
        reverb.id = 5; reverb.kind = Track::Kind::bus; reverb.name = "Reverb";
        s.tracks = { group, audio, midi, bus, reverb };
        return s;
    }

    bool sameCurve (const exchange::Curve& a, const exchange::Curve& b, double tolerance = 1.0e-3)
    {
        for (double t = 0.0; t < 12.0; t += 0.0371)
            if (! near (exchange::curveAt (a, t), exchange::curveAt (b, t), tolerance))
                return false;
        return ! a.empty() == ! b.empty();
    }

    const Track* named (const exchange::Song& s, const juce::String& name)
    {
        for (const auto& t : s.tracks)
            if (t.name == name)
                return &t;
        return nullptr;
    }

    void zipWith (const juce::File& file, const juce::String& project, const std::vector<std::pair<juce::String, juce::File>>& files)
    {
        juce::ZipFile::Builder zip;
        zip.addEntry (std::make_unique<juce::MemoryInputStream> (project.toRawUTF8(), project.getNumBytesAsUTF8(), true), 6, "project.xml", juce::Time());
        for (const auto& [path, f] : files)
            zip.addFile (f, 1, path);
        juce::FileOutputStream out (file);
        zip.writeToStream (out, nullptr);
    }

    /** Momento del archivo que suena en ese segundo de la canción (−1: silencio), según la rampa. */
    double sourceAt (const Track& t, double second)
    {
        for (const auto& c : t.clips)
            if (second >= c.start && second < c.end())
                return c.offset + second - c.start;
        return -1.0;
    }
}

TEST_CASE ("vstpreset: ida y vuelta, y el identificador que le da JUCE")
{
    const auto state = vst3State ("hola", "mundo");
    const auto preset = plugins::toVstPreset (classId, state);
    CHECK (preset.getSize() == 48 + 4 + 5 + 8 + 2 * 20);
    juce::String owner;
    CHECK (plugins::fromVstPreset (preset, owner) == state);
    CHECK (owner == classId);
    auto broken = preset;
    broken.setSize (60);
    CHECK (plugins::fromVstPreset (broken, owner).isEmpty());
    CHECK (plugins::toVstPreset ("no", state).isEmpty());
    juce::uint32 hash = 0;
    for (const juce::uint32 part : { 0x01234567u, 0x89abcdefu, 0x00112233u, 0x44556677u })
        hash = hash * 31u + part;
    CHECK (plugins::juceIdForClass (classId) == juce::String::toHexString (static_cast<int> (hash)));
}

TEST_CASE ("DAWproject: una canción completa va y vuelve igual")
{
    Folder f;
    const auto song = fullSong (f.root.getChildFile ("origen"));
    exchange::Report out, in;
    auto file = f.root.getChildFile ("tema.dawproject");
    REQUIRE (exchange::writeDawProject (song, file, {}, out).isEmpty());
    if (const auto keep = juce::SystemStats::getEnvironmentVariable ("AMT_KEEP", {}); keep.isNotEmpty())
        file.copyFileTo (juce::File (keep).getChildFile ("tema.dawproject"));         // para validarlo con el esquema oficial
    const auto audio = f.root.getChildFile ("Audio");
    audio.createDirectory();
    exchange::Song back;
    REQUIRE (exchange::readDawProject (file, audio, back, {}, in).isEmpty());
    for (const auto& n : in.notes)
        std::cout << n << "\n";
    CHECK (in.notes.isEmpty());

    CHECK (back.tempo == song.tempo);
    REQUIRE (back.markers.size() == 2);
    CHECK (near (back.markers[1].seconds, 5.0) && back.markers[1].name == song.markers[1].name);
    CHECK (near (back.master.volume, 0.9));
    CHECK (sameCurve (back.master.volumeCurve, song.master.volumeCurve));
    REQUIRE (back.tracks.size() == 5);
    const auto *g = named (back, "Guitarra"), *bus = named (back, "Guitarras"), *reverb = named (back, "Reverb"), *midi = named (back, "Piano"), *group = named (back, "Carpeta");
    REQUIRE (g != nullptr && bus != nullptr && reverb != nullptr && midi != nullptr && group != nullptr);
    CHECK (group->kind == Track::Kind::folder && bus->kind == Track::Kind::bus && reverb->kind == Track::Kind::bus);
    CHECK (g->folder == group->id && midi->folder == group->id && g->output == bus->id && midi->output == 0);
    CHECK (near (g->volume, 0.5) && near (g->pan, -0.4) && g->colour == juce::Colour (0xff123456));
    REQUIRE (g->clips.size() == 2);
    const auto &c = g->clips[0], &want = song.tracks[1].clips[0];
    CHECK (near (c.start, want.start) && near (c.offset, want.offset) && near (c.length, want.length));
    CHECK (near (c.fadeIn, want.fadeIn) && near (c.fadeOut, want.fadeOut) && near (c.gainDb, want.gainDb, 0.01));
    CHECK (c.file == g->clips[1].file && c.file.isAChildOf (audio));           // un archivo, una vez
    CHECK (near (g->clips[1].start, 8.0) && near (g->clips[1].offset, 2.0) && near (g->clips[1].length, 1.5) && near (g->clips[1].gainDb, 0.0));
    CHECK (sameCurve (g->volumeCurve, song.tracks[1].volumeCurve) && sameCurve (g->panCurve, song.tracks[1].panCurve) && sameCurve (g->muteCurve, song.tracks[1].muteCurve));
    REQUIRE (g->sends.size() == 1);
    CHECK (g->sends[0].bus == reverb->id && g->sends[0].preFader && near (g->sends[0].level, 0.7) && sameCurve (g->sends[0].automation, song.tracks[1].sends[0].automation));

    REQUIRE (g->devices.size() == 3);
    for (const std::size_t i : { std::size_t (0), std::size_t (1) })
    {
        const auto &d = g->devices[i], &w = song.tracks[1].devices[i];
        CHECK (d.kind == w.kind && d.bypassed == w.bypassed);
        for (const auto& [param, value] : w.values)
            CHECK (d.values.count (param) == 1 && near (d.values.at (param), value));
        for (const auto& [param, curve] : w.automation)
            CHECK (d.automation.count (param) == 1 && sameCurve (d.automation.at (param), curve));
    }
    CHECK (g->devices[2].classId == classId && g->devices[2].state == song.tracks[1].devices[2].state);
    CHECK (g->devices[2].automation.count ("3000000001") == 1);

    CHECK (midi->kind == Track::Kind::midi && ! midi->drums);
    REQUIRE (midi->clips.size() == 1 && midi->clips[0].midi.notes.size() == 3);
    for (std::size_t i = 0; i < 3; ++i)
    {
        const auto &n = midi->clips[0].midi.notes[i], &w = song.tracks[2].clips[0].midi.notes[i];
        CHECK (near (n.start, w.start) && near (n.length, w.length) && n.pitch == w.pitch && n.velocity == w.velocity && n.bend.size() == w.bend.size());
    }
    CHECK (near (midi->clips[0].midi.notes[1].bend[1].seconds, 0.5) && near (midi->clips[0].midi.notes[1].bend[1].semitones, 2.0));
    REQUIRE (midi->clips[0].midi.controls.size() == 2);
    CHECK (near (midi->clips[0].midi.controls[1].seconds, 3.0) && near (midi->clips[0].midi.controls[1].value, 127.0) && midi->clips[0].midi.controls[0].ramp);
    REQUIRE (midi->devices.size() == 1);
    CHECK (midi->devices[0].instrument);
}

TEST_CASE ("DAWproject: abre una canción de otro programa (estirada, en bucle, con tomas dentro de tomas)")
{
    Folder f;
    const auto wav = ramp (f.root.getChildFile ("a.wav"), 2.0, 1, 44100.0);
    // A 150 lpm un pulso son 0,4 s
    const auto project = juce::String::fromUTF8 (R"(<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Project version="1.0"><Application name="Bitwig Studio" version="5.0"/>
<Transport><Tempo max="666" min="20" unit="bpm" value="150" id="t"/><TimeSignature denominator="4" numerator="4" id="s"/></Transport>
<Structure>
 <Track contentType="audio" id="a" name="Bucle" color="#a2eabf"><Channel destination="m" role="regular" solo="false" id="ac"><Volume max="2" min="0" unit="decibel" value="-6.0206" id="av"/><Pan max="1" min="0" unit="normalized" value="0.75" id="ap"/></Channel></Track>
 <Track contentType="audio notes" id="h" name="Mixta"><Channel destination="g" role="regular" id="hc"><Devices><ClapPlugin deviceName="Surge XT" deviceRole="instrument" id="cp"/></Devices></Channel></Track>
 <Track contentType="tracks" id="gt" name="Grupo"><Channel destination="m" role="submix" id="g"/><Track contentType="notes" id="d" name="Bater&#xed;a"><Channel destination="g" role="regular" id="dc"/></Track></Track>
 <Track contentType="audio notes" id="mt" name="Master"><Channel role="master" id="m"><Volume unit="linear" value="0.5" id="mv"/></Channel></Track>
</Structure>
<Arrangement id="ar"><Lanes timeUnit="beats" id="l">
 <Lanes track="a" id="l1"><Clips id="c1">
  <Clip time="4" duration="10" playStart="1" loopStart="0" loopEnd="4" fadeTimeUnit="beats" fadeInTime="0.5" fadeOutTime="0" name="Riff"><Clips id="c2">
   <Clip time="0" duration="5" contentTimeUnit="beats" playStart="0"><Warps contentTimeUnit="seconds" timeUnit="beats" id="w"><Audio algorithm="stretch" channels="1" duration="2" sampleRate="44100" id="au"><File path="audio/a.wav"/></Audio><Warp time="0" contentTime="0"/><Warp time="5" contentTime="2"/></Warps></Clip></Clips></Clip>
  <Clip time="20" duration="5" contentTimeUnit="beats" playStart="0" name="Estirada"><Warps contentTimeUnit="seconds" timeUnit="beats" id="w2"><Audio channels="1" duration="2" sampleRate="44100" id="au2"><File path="audio/a.wav"/></Audio><Warp time="0" contentTime="0"/><Warp time="4" contentTime="1"/><Warp time="5" contentTime="2"/></Warps></Clip>
  <Clip time="30" duration="2" enable="false" name="Callada"><Audio channels="1" duration="2" sampleRate="44100"><File path="audio/a.wav"/></Audio></Clip>
 </Clips><Points unit="decibel" id="p1"><Target parameter="av"/><RealPoint time="0" value="-inf" interpolation="linear"/><RealPoint time="5" value="0" interpolation="linear"/></Points></Lanes>
 <Lanes track="h" id="l2"><Clips id="c3">
  <Clip time="0" duration="2" contentTimeUnit="seconds" playStart="0.5"><Audio channels="1" duration="2" sampleRate="44100"><File path="audio/a.wav"/></Audio></Clip>
  <Clip time="8" duration="4" playStart="0"><Notes id="n1"><Note time="0" duration="1" channel="0" key="60" vel="1.0"/><Note time="3.5" duration="2" channel="0" key="62" vel="0.5"/><Note time="5" duration="1" channel="0" key="64" vel="0.5"/></Notes></Clip></Clips></Lanes>
 <Lanes track="d" id="l3"><Clips id="c4"><Clip time="0" duration="8" loopStart="0" loopEnd="2" playStart="0"><Notes id="n2"><Note time="0" duration="0.5" channel="9" key="36" vel="0.8"/><Note time="1" duration="0.5" channel="9" key="38" vel="0.8"/></Notes></Clip>
  <Clip time="8" duration="2" reference="n2"/></Clips></Lanes>
</Lanes></Arrangement><Scenes/></Project>)");
    const auto file = f.root.getChildFile ("ajena.dawproject");
    zipWith (file, project, { { "audio/a.wav", wav } });
    const auto audio = f.root.getChildFile ("Audio");
    audio.createDirectory();
    exchange::Song s;
    exchange::Report r;
    REQUIRE (exchange::readDawProject (file, audio, s, {}, r).isEmpty());

    const auto *a = named (s, "Bucle"), *mixed = named (s, "Mixta"), *notes = named (s, "Mixta (MIDI)"), *g = named (s, "Grupo"), *d = named (s, juce::String::fromUTF8 ("Batería"));
    REQUIRE (a != nullptr && mixed != nullptr && notes != nullptr && g != nullptr && d != nullptr);
    CHECK (near (a->volume, 0.5) && near (a->pan, 0.5) && near (s.master.volume, 0.5));
    // Bucle: del pulso 4 al 14, empezando en el 1 de dentro y dando vueltas entre 0 y 4 (sin estirar: 2 s son 5 pulsos)
    for (const double beat : { 4.1, 6.9, 7.1, 10.9, 11.1, 13.9 })
    {
        const double inside = std::fmod (beat - 4.0 + 1.0, 4.0);
        CHECK (near (sourceAt (*a, beat * 0.4), inside * 0.4, 1.0e-3));
    }
    CHECK (sourceAt (*a, 14.1 * 0.4) < 0.0);
    CHECK (near (a->clips[0].fadeIn, 0.2) && near (a->clips[1].fadeIn, 0.0));
    // La estirada: marcas en segundos, y la desactivada no está
    REQUIRE (a->clips.size() == 4);
    REQUIRE (a->clips[3].warp.size() == 3);
    CHECK (near (a->clips[3].warp[1].first, 1.6) && near (a->clips[3].warp[1].second, 1.0));
    CHECK (near (exchange::curveAt (a->volumeCurve, 1.0), 0.5) && near (exchange::curveAt (a->volumeCurve, 0.0), 0.0));
    // Audio y notas en la misma pista: dos pistas en el mismo bus
    CHECK (g->kind == Track::Kind::bus && mixed->output == g->id && notes->output == g->id && d->output == g->id && d->folder == g->id);
    REQUIRE (mixed->clips.size() == 1 && notes->clips.size() == 1);
    CHECK (near (mixed->clips[0].offset, 0.5) && near (mixed->clips[0].length, 0.8));
    REQUIRE (notes->clips[0].midi.notes.size() == 2);
    CHECK (near (notes->clips[0].start, 3.2) && near (notes->clips[0].midi.notes[1].start, 1.4) && near (notes->clips[0].midi.notes[1].length, 0.2));
    CHECK (d->drums && d->clips.size() == 2 && d->clips[0].midi.notes.size() == 8 && d->clips[1].midi.notes.size() == 2);
    CHECK (r.notes.joinIntoString ("|").contains ("Surge XT"));

    // Y queda como proyecto que se abre, con lo estirado ya calculado
    juce::File folder;
    exchange::Report r2;
    REQUIRE (exchange::importSong (f.root.getChildFile ("Proyecto"), [&] (const juce::File& to, exchange::Song& song) { return exchange::readDawProject (file, to, song, {}, r2); },
                                   {}, {}, r2, folder).isEmpty());
    studio::StudioEngine e;
    e.prepare (48000.0, 256, 0, 0);
    CHECK (e.openProject (folder).isEmpty());
    REQUIRE (e.getNumTracks() == 5 && e.getTrack (0).clips.size() == 4);
    const auto& stretched = e.getTrack (0).clips[3];
    CHECK (near (static_cast<double> (stretched.length) / 48000.0, 2.0, 0.01));
    CHECK (near (e.getTempo(), 150.0) && e.isDrumTrack (3));
}

TEST_CASE ("DAWproject: archivos rotos o con malas intenciones no hacen nada")
{
    Folder f;
    const auto audio = f.root.getChildFile ("dentro/Audio");
    audio.createDirectory();
    exchange::Song s;
    exchange::Report r;
    const auto bad = f.root.getChildFile ("dentro/malo.dawproject");
    bad.replaceWithText ("esto no es un zip");
    CHECK (exchange::readDawProject (bad, audio, s, {}, r).isNotEmpty());
    bad.deleteFile();
    zipWith (bad, "<!DOCTYPE x [<!ENTITY a \"b\">]><Project version=\"1.0\"/>", {});
    CHECK (exchange::readDawProject (bad, audio, s, {}, r).isNotEmpty());

    // Rutas que se salen de su carpeta: ni se leen fuera ni se escriben fuera
    const auto secret = ramp (f.root.getChildFile ("fuera.wav"), 0.5);
    const auto inside = ramp (f.root.getChildFile ("b.wav"), 0.5);
    bad.deleteFile();
    zipWith (bad, juce::String (R"(<Project version="1.0"><Structure><Track contentType="audio" id="a" name="x"><Channel id="c"/></Track></Structure><Arrangement><Lanes timeUnit="seconds"><Clips track="a">
<Clip time="0" duration="0.4"><Audio channels="2" duration="0.5" sampleRate="48000"><File external="true" path="../fuera.wav"/></Audio></Clip>
<Clip time="1" duration="0.4"><Audio channels="2" duration="0.5" sampleRate="48000"><File external="true" path="SECRET"/></Audio></Clip>
<Clip time="2" duration="0.4"><Audio channels="2" duration="0.5" sampleRate="48000"><File path="../../escapa.wav"/></Audio></Clip>
</Clips></Lanes></Arrangement></Project>)").replace ("SECRET", secret.getFullPathName()), { { "../../escapa.wav", inside } });
    CHECK (exchange::readDawProject (bad, audio, s, {}, r).isEmpty());
    REQUIRE (s.tracks.size() == 1);
    CHECK (s.tracks[0].clips.size() == 1);                              // solo la que iba en el zip, y ha caído dentro
    CHECK (s.tracks[0].clips.empty() || s.tracks[0].clips[0].file.isAChildOf (audio));
    CHECK (! f.root.getChildFile ("escapa.wav").exists());

    // Sin pistas no hay proyecto, y no queda la carpeta
    bad.deleteFile();
    zipWith (bad, "<Project version=\"1.0\"><Structure/></Project>", {});
    juce::File folder;
    CHECK (exchange::importSong (f.root.getChildFile ("Nada"), [&] (const juce::File& to, exchange::Song& song) { return exchange::readDawProject (bad, to, song, {}, r); }, {}, {}, r, folder).isNotEmpty());
    CHECK (! f.root.getChildFile ("Nada").exists());
}

TEST_CASE ("Intercambio: un proyecto de aquí sale con lo que suena")
{
    Folder f;
    studio::StudioEngine e;
    e.prepare (48000.0, 256, 0, 0);
    const auto folder = f.root.getChildFile ("Tema");
    REQUIRE (e.newProject (folder, false).isEmpty());
    juce::AudioBuffer<float> audio (1, 96000);
    audio.clear();
    REQUIRE (e.addRenderedClip ("Toma", audio, 0).isEmpty());
    studio::MidiSequence seq;
    seq.notes = { { 0.0, 0.5, 60, 100 }, { 1.0, 0.5, 62, 90 } };
    seq.length = 2.0;
    REQUIRE (e.addMidiSequence ("Notas", seq, 48000).isEmpty());
    // Otra grabación encima de la mitad de la toma
    REQUIRE (e.importAudio (0, ramp (f.root.getChildFile ("encima.wav"), 0.5), 48000).isEmpty());
    REQUIRE (e.setAutomationPoints (0, { studio::AutomationTarget::volume, 0, {} }, { { 0, 0.2f, studio::AutomationSegment::curve, 0.8f }, { 48000, 1.0f } }, "x"));
    REQUIRE (e.saveProject().isEmpty());

    exchange::Song s;
    exchange::Report r;
    REQUIRE (exchange::readProject (folder, s, r).isEmpty());
    REQUIRE (s.tracks.size() == 2);
    REQUIRE (s.tracks[0].clips.size() == 3);                            // antes, encima y después
    CHECK (near (s.tracks[0].clips[1].start, 1.0) && near (s.tracks[0].clips[1].length, 0.5) && near (s.tracks[0].clips[2].offset, 1.5));
    REQUIRE (s.tracks[1].clips.size() == 1 && s.tracks[1].clips[0].midi.notes.size() == 2);
    CHECK (near (s.tracks[1].clips[0].start, 1.0) && near (s.tracks[1].clips[0].midi.notes[1].start, 1.0, 0.002));
    std::vector<studio::AutomationPoint> points { { 0, 0.2f, studio::AutomationSegment::curve, 0.8f }, { 48000, 1.0f } };
    for (const double t : { 0.1, 0.4, 0.8 })
        CHECK (near (exchange::curveAt (s.tracks[0].volumeCurve, t), static_cast<double> (studio::automationValueAt (points, studio::AutomationShape::linear, static_cast<std::int64_t> (t * 48000.0))), 0.01));
    CHECK (r.notes.size() == 1);                                       // el instrumento de la pista MIDI es de aquí
}

TEST_CASE ("AAF: el montaje de audio va y vuelve")
{
    Folder f;
    auto song = fullSong (f.root.getChildFile ("origen"));
    song.tracks[1].devices.clear();
    // Una pista mono, a otra frecuencia y con un fundido pegado a la toma siguiente
    Track mono;
    mono.id = 9; mono.name = juce::String::fromUTF8 ("Voz ñ"); mono.volume = 0.8; mono.pan = 0.5;
    exchange::Clip a;
    a.name = "voz"; a.file = ramp (f.root.getChildFile ("voz.wav"), 4.0, 1, 44100.0);
    a.start = 0.0; a.offset = 1.0; a.length = 1.0; a.fadeIn = 0.2; a.fadeOut = 0.3;
    auto b = a;
    b.start = 1.0; b.offset = 0.0; b.length = 2.0; b.fadeIn = 0.4; b.fadeOut = 0.0; b.gainDb = 3.0;
    mono.clips = { a, b };
    mono.panCurve = { { 0.0, -1.0, false }, { 2.0, 1.0, false } };
    song.tracks.push_back (mono);

    exchange::Report out, in;
    const auto file = f.root.getChildFile ("tema.aaf");
    REQUIRE (exchange::writeAaf (song, file, {}, out).isEmpty());
    if (const auto keep = juce::SystemStats::getEnvironmentVariable ("AMT_KEEP", {}); keep.isNotEmpty())
        file.copyFileTo (juce::File (keep).getChildFile ("tema.aaf"));                 // para abrirlo con otras herramientas
    const auto audio = f.root.getChildFile ("Audio");
    audio.createDirectory();
    exchange::Song back;
    REQUIRE (exchange::readAaf (file, audio, back, {}, in).isEmpty());
    CHECK (back.title == "Prueba");
    REQUIRE (back.tracks.size() == 3);                                  // la estéreo son dos
    const auto *left = named (back, "Guitarra.L"), *right = named (back, "Guitarra.R"), *voice = named (back, mono.name);
    REQUIRE (left != nullptr && right != nullptr && voice != nullptr);
    CHECK (near (left->pan, -1.0) && near (right->pan, 1.0) && near (voice->volume, 0.8));
    CHECK (sameCurve (left->volumeCurve, song.tracks[1].volumeCurve) && sameCurve (voice->panCurve, mono.panCurve));
    for (const auto& [got, want] : { std::pair (left, &song.tracks[1]), std::pair (right, &song.tracks[1]), std::pair (voice, &mono) })
    {
        REQUIRE (got->clips.size() == want->clips.size());
        for (std::size_t i = 0; i < want->clips.size(); ++i)
        {
            const auto &c = got->clips[i], &w = want->clips[i];
            CHECK (near (c.start, w.start) && near (c.offset, w.offset) && near (c.length, w.length));
            CHECK (near (c.fadeIn, w.fadeIn) && near (c.fadeOut, w.fadeOut) && near (c.gainDb, w.gainDb, 0.001));
        }
    }
    // El audio es el mismo: la rampa dice qué momento suena
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    for (const auto* t : { left, right, voice })
    {
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (t->clips[0].file));
        REQUIRE (reader != nullptr);
        CHECK (near (reader->sampleRate, 48000.0) || near (reader->sampleRate, 44100.0));
        juce::AudioBuffer<float> one (1, 1);
        reader->read (&one, 0, 1, static_cast<juce::int64> (2.0 * reader->sampleRate), true, false);
        CHECK (near (static_cast<double> (one.getSample (0, 0)), 0.1, 1.0e-4));
    }
    CHECK (out.notes.joinIntoString ("|").contains ("Piano"));
}

TEST_CASE ("AAF: un archivo roto se rechaza o se lee a medias, pero no hace daño")
{
    Folder f;
    auto song = fullSong (f.root.getChildFile ("origen"));
    song.tracks.resize (2);
    const auto file = f.root.getChildFile ("bueno.aaf");
    exchange::Report r;
    REQUIRE (exchange::writeAaf (song, file, {}, r).isEmpty());
    juce::MemoryBlock good;
    file.loadFileAsData (good);
    juce::Random random (7);
    const auto audio = f.root.getChildFile ("Audio");
    const auto broken = f.root.getChildFile ("roto.aaf");
    // Lo de después del audio: tablas, carpetas y propiedades
    const int from = static_cast<int> (good.getSize()) * 9 / 10;
    for (int turn = 0; turn < 60; ++turn)
    {
        auto bad = good;
        for (int i = 0; i < 1 + turn * 4; ++i)
            bad[static_cast<std::size_t> (random.nextBool() ? random.nextInt (4096) : from + random.nextInt (static_cast<int> (good.getSize()) - from))] = static_cast<char> (random.nextInt (256));
        if (turn % 6 == 5)
            bad.setSize (static_cast<std::size_t> (random.nextInt (static_cast<int> (good.getSize()))));
        broken.replaceWithData (bad.getData(), bad.getSize());
        audio.deleteRecursively();
        audio.createDirectory();
        exchange::Song s;
        exchange::Report ignored;
        exchange::readAaf (broken, audio, s, {}, ignored);
    }
    CHECK (true);
}
