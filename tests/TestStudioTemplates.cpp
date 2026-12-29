// Plantillas, presets de pista, capturar lo tocado, «Guardar como» y estirar tomas.
#include "TestFramework.h"

#include "studio/ClipStretch.h"
#include "studio/ProjectPackage.h"
#include "studio/StudioEngine.h"

#include <cmath>
#include <numbers>

using namespace amt;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 256;

    struct Studio
    {
        juce::File root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-plantillas-" + juce::Uuid().toString());
        studio::StudioEngine engine;

        Studio()
        {
            root.createDirectory();
            engine.prepare (rate, block, 0, 0);
        }
        ~Studio()
        {
            engine.closeProject();
            root.deleteRecursively();
        }

        /** Procesa bloques; en el primero llegan esos mensajes. */
        void run (int blocks, const juce::MidiBuffer& first = {})
        {
            std::vector<float> l (block), r (block);
            float* outputs[2] = { l.data(), r.data() };
            for (int b = 0; b < blocks; ++b)
            {
                engine.beginBlock (block);
                studio::StudioEngine::LiveSources live;
                live.midi = b == 0 ? &first : nullptr;
                engine.process (nullptr, 0, live, outputs, 2, block);
            }
        }
        void note (int pitch, bool down)
        {
            juce::MidiBuffer m;
            m.addEvent (down ? juce::MidiMessage::noteOn (1, pitch, 0.8f) : juce::MidiMessage::noteOff (1, pitch), 0);
            run (1, m);
        }
    };

    juce::AudioBuffer<float> sine (double hz, double seconds)
    {
        juce::AudioBuffer<float> b (1, static_cast<int> (seconds * rate));
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, 0.5f * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / rate)));
        return b;
    }

    /** Frecuencia por cruces con cero, sin los bordes. */
    double pitchOf (const juce::AudioBuffer<float>& b)
    {
        const int from = b.getNumSamples() / 4, to = b.getNumSamples() * 3 / 4;
        int crossings = 0, first = -1, last = -1;
        for (int i = from; i < to; ++i)
            if (b.getSample (0, i - 1) < 0.0f && b.getSample (0, i) >= 0.0f)
            {
                first = first < 0 ? i : first;
                last = i;
                ++crossings;
            }
        return crossings > 1 ? (crossings - 1) * rate / (last - first) : 0.0;
    }
}

TEST_CASE ("Proyecto nuevo: con las pistas de siempre o sin ninguna")
{
    Studio s;
    REQUIRE (s.engine.newProject (s.root.getChildFile ("a")).isEmpty());
    CHECK (s.engine.getNumTracks() == 3);
    REQUIRE (s.engine.newProject (s.root.getChildFile ("b"), false).isEmpty());
    CHECK (s.engine.getNumTracks() == 0);
    CHECK (! s.engine.canUndo());
}

TEST_CASE ("Plantilla: pistas, buses, pedales y tempo; sin tomas, marcadores ni automatización")
{
    Studio s;
    auto& e = s.engine;
    REQUIRE (e.newProject (s.root.getChildFile ("origen"), false).isEmpty());
    e.setTempo (87.0);
    const int bus = e.addBus ("Sala"), voice = e.addTrack ("Voz", studio::TrackSource::input, 1, false), keys = e.addTrack ("Teclas", studio::TrackSource::midi, 0, false);
    REQUIRE (bus == 0 && voice == 1 && keys == 2);
    e.getChain (voice).insert (0, fx::createBuiltinSlot ("compressor"));
    e.chainStructureChanged (voice);
    REQUIRE (e.addSend (voice, e.getTrack (bus).id) >= 0);
    e.getControls (voice).volume.store (0.33f);
    e.getControls (voice).viewHeight.store (150);
    REQUIRE (e.addMidiClip (keys, 0, 48000) >= 0);
    e.addMarker (4800, "Estrofa");
    e.setAutomationPoints (voice, { studio::AutomationTarget::volume, 0, {} }, { { 0, 0.5f }, { 48000, 1.0f } }, "x");
    const auto xml = e.createTemplate();

    REQUIRE (e.newProject (s.root.getChildFile ("nuevo"), *xml).isEmpty());
    REQUIRE (e.getNumTracks() == 3);
    CHECK (std::abs (e.getTempo() - 87.0) < 1.0e-9);
    CHECK (e.getMarkers().empty());
    CHECK (e.getTrack (0).isBus());
    CHECK (e.getTrack (1).inputChannel == 1);
    CHECK (std::abs (e.getControls (1).volume.load() - 0.33f) < 1.0e-4f);
    CHECK (e.getControls (1).viewHeight.load() == 150);
    CHECK (e.getChain (1).size() == 1);
    CHECK (e.findSend (1, e.getTrack (0).id) != nullptr);
    CHECK (e.getAutomation (1).empty());
    CHECK (e.getTrack (2).isMidi() && e.getTrack (2).clips.empty());
    CHECK (! e.canUndo());
    // Se guarda y se vuelve a abrir igual
    REQUIRE (e.openProject (s.root.getChildFile ("nuevo")).isEmpty());
    CHECK (e.getNumTracks() == 3);
    CHECK (e.getControls (1).viewHeight.load() == 150);
}

TEST_CASE ("Plantilla: lo que no lo es se rechaza sin tocar el proyecto abierto")
{
    Studio s;
    REQUIRE (s.engine.newProject (s.root.getChildFile ("a")).isEmpty());
    const juce::XmlElement other ("OTRACOSA");
    CHECK (s.engine.newProject (s.root.getChildFile ("b"), other).isNotEmpty());
    juce::XmlElement future ("AMTPROJECT");
    future.setAttribute ("version", 999);
    CHECK (s.engine.newProject (s.root.getChildFile ("b"), future).isNotEmpty());
    CHECK (s.engine.getProjectName() == "a" && s.engine.getNumTracks() == 3);
    CHECK (! s.root.getChildFile ("b").exists());
}

TEST_CASE ("Preset de pista: pista nueva con su sonido, conectada al bus que se llame igual")
{
    Studio s;
    auto& e = s.engine;
    REQUIRE (e.newProject (s.root.getChildFile ("a"), false).isEmpty());
    const int bus = e.addBus ("Coros"), t = e.addTrack ("Bajo", studio::TrackSource::midi, 0, false);
    e.setTrackInstrument (t, nullptr, { "synth", {}, "Sintetizador", 2 }, false);
    e.getTrackInstrument (t)->setParameter (0, e.getTrackInstrument (t)->getParameter (0));
    const auto parameters = e.getTrackInstrument (t)->parameters().size();
    REQUIRE (parameters > 0);
    REQUIRE (e.setTrackOutput (t, e.getTrack (bus).id));
    e.getControls (t).pan.store (-0.4f);
    e.getControls (t).mute.store (true);
    e.addMidiClip (t, 0, 48000);
    const auto preset = e.createTrackPreset (t);
    REQUIRE (preset != nullptr);
    CHECK (preset->getChildByName ("CLIP") == nullptr);

    juce::String error;
    const int added = e.addTrackFromPreset (*preset, error);
    REQUIRE (added == 2 && error.isEmpty());
    CHECK (e.getTrack (added).name == "Bajo");
    CHECK (e.getTrack (added).id != e.getTrack (t).id);
    CHECK (e.getTrack (added).outputBus == e.getTrack (bus).id);
    CHECK (std::abs (e.getControls (added).pan.load() + 0.4f) < 1.0e-4f);
    CHECK (! e.getControls (added).mute.load());
    CHECK (e.getTrack (added).clips.empty());
    REQUIRE (e.getTrackInstrument (added) != nullptr);
    CHECK (e.getTrackInstrument (added)->parameters().size() == parameters);
    REQUIRE (e.undo());
    CHECK (e.getNumTracks() == 2);

    // En una canción sin ese bus, sale por el máster
    REQUIRE (e.newProject (s.root.getChildFile ("b"), false).isEmpty());
    REQUIRE (e.addTrackFromPreset (*preset, error) == 0);
    CHECK (e.getTrack (0).outputBus == 0);
    CHECK (e.addTrackFromPreset (juce::XmlElement ("OTRACOSA"), error) == -1);
    CHECK (error.isNotEmpty());
}

TEST_CASE ("Preset de pista: ponerlo en otra cambia el sonido, no las tomas ni el nombre")
{
    Studio s;
    auto& e = s.engine;
    REQUIRE (e.newProject (s.root.getChildFile ("a"), false).isEmpty());
    const int from = e.addTrack ("Voz", studio::TrackSource::input, 0, false), to = e.addTrack ("Coro", studio::TrackSource::input, 3, false),
              midi = e.addTrack ("Teclas", studio::TrackSource::midi, 0, false);
    e.getChain (from).insert (0, fx::createBuiltinSlot ("reverb"));
    e.chainStructureChanged (from);
    e.getControls (from).volume.store (0.2f);
    const auto preset = e.createTrackPreset (from);
    REQUIRE (e.applyTrackPreset (to, *preset).isEmpty());
    CHECK (e.getChain (to).size() == 1);
    CHECK (e.getTrack (to).name == "Coro" && e.getTrack (to).inputChannel == 3);
    CHECK (std::abs (e.getControls (to).volume.load() - 0.2f) < 1.0e-4f);
    REQUIRE (e.undo());
    CHECK (e.getChain (to).size() == 0);
    CHECK (std::abs (e.getControls (to).volume.load() - 0.8f) < 1.0e-4f);
    CHECK (e.applyTrackPreset (midi, *preset).isNotEmpty());        // audio en una pista MIDI

    e.setTrackInstrument (midi, nullptr, { "synth", {}, "Sintetizador", 1 }, false);
    const auto keys = e.createTrackPreset (midi);
    const int other = e.addTrack ("Otra", studio::TrackSource::midi, 0, false);
    REQUIRE (e.applyTrackPreset (other, *keys).isEmpty());
    CHECK (e.getTrackInstrumentRef (other).kind == "synth");
    REQUIRE (e.getTrackInstrument (other) != nullptr);
    CHECK (! e.getTrackInstrument (other)->parameters().empty());
}

TEST_CASE ("Capturar: tocado con la canción parada, desde el cursor y en una pista nueva")
{
    Studio s;
    auto& e = s.engine;
    REQUIRE (e.newProject (s.root.getChildFile ("a"), false).isEmpty());
    int track = -1;
    CHECK (e.captureMidi (track).isNotEmpty());         // aún no se ha tocado nada
    e.locate (24000);
    s.run (20);
    s.note (60, true);
    s.run (99);
    s.note (60, false);
    s.note (64, true);
    s.run (49);
    s.note (64, false);
    CHECK (e.canCaptureMidi());
    REQUIRE (e.captureMidi (track).isEmpty());
    REQUIRE (track == 0 && e.getTrack (0).isMidi() && e.getTrack (0).clips.size() == 1);
    const auto clip = e.getClip (e.getTrack (0).clips[0].clipId);
    REQUIRE (clip->midi->notes.size() == 2);
    CHECK (e.getTrack (0).clips[0].start == 24000);
    CHECK (clip->midi->notes[0].start < 1.0e-6);
    CHECK (std::abs (clip->midi->notes[0].length - 100.0 * block / rate) < 1.0e-6);
    CHECK (std::abs (clip->midi->notes[1].start - 101.0 * block / rate) < 1.0e-6);
    CHECK (! e.canCaptureMidi());                       // lo capturado no se repite
    REQUIRE (e.undo());
    CHECK (e.getNumTracks() == 0);                      // pista y toma, un paso
}

TEST_CASE ("Capturar: con la canción sonando cae en su sitio, y en bucle una toma por vuelta")
{
    Studio s;
    auto& e = s.engine;
    REQUIRE (e.newProject (s.root.getChildFile ("a"), false).isEmpty());
    e.setTempo (120.0);                                 // un compás: 2 s = 96000 muestras = 375 bloques
    e.setClickEnabled (false);
    int track = e.addTrack ("Teclas", studio::TrackSource::midi, 0, false);
    e.setLoopRange (96000, 192000);
    e.setLoopEnabled (true);
    e.locate (96000);
    e.play();
    s.run (100);
    s.note (60, true);
    s.run (9);
    s.note (60, false);
    s.run (264);                                        // termina la primera vuelta
    s.run (50);
    s.note (67, true);
    s.run (9);
    s.note (67, false);
    e.stop();
    s.run (4);
    REQUIRE (e.captureMidi (track).isEmpty());
    const auto& clips = e.getTrack (0).clips;
    REQUIRE (clips.size() == 2);
    for (int k = 0; k < 2; ++k)
    {
        const auto& c = clips[static_cast<size_t> (k)];
        CHECK (c.start == 96000);
        CHECK (c.length == 96000);
        const auto& notes = e.getClip (c.clipId)->midi->notes;
        REQUIRE (notes.size() == 1);
        CHECK (notes[0].pitch == (k == 0 ? 60 : 67));
        CHECK (std::abs (notes[0].start - (k == 0 ? 100.0 : 50.0) * block / rate) < 0.02);
        CHECK (std::abs (notes[0].length - 10.0 * block / rate) < 1.0e-6);
    }
}

TEST_CASE ("Capturar: lo grabado no se vuelve a ofrecer")
{
    Studio s;
    auto& e = s.engine;
    REQUIRE (e.newProject (s.root.getChildFile ("a"), false).isEmpty());
    e.setCountInBars (0);
    const int t = e.addTrack ("Teclas", studio::TrackSource::midi, 0, false);
    s.note (50, true);
    s.note (50, false);
    CHECK (e.canCaptureMidi());
    e.getControls (t).armed.store (true);
    REQUIRE (e.record().isEmpty());
    s.run (5);
    s.note (60, true);
    s.run (5);
    s.note (60, false);
    e.stop();
    s.run (1);
    e.completeRecording (true);
    CHECK (e.getTrack (t).clips.size() == 1);
    CHECK (! e.canCaptureMidi());
}

TEST_CASE ("Guardar como: la copia sigue con todo y la original no cambia")
{
    Studio s;
    auto& e = s.engine;
    const auto from = s.root.getChildFile ("original"), to = s.root.getChildFile ("copia");
    REQUIRE (e.newProject (from, false).isEmpty());
    REQUIRE (e.addRenderedClip ("Tono", sine (220.0, 1.0), 0).isEmpty());
    const int keys = e.addTrack ("Teclas", studio::TrackSource::midi, 0, false);
    REQUIRE (e.saveProject().isEmpty());
    // Esto queda sin guardar: solo tiene que estar en la copia
    REQUIRE (e.addMidiClip (keys, 0, 48000) >= 0);
    REQUIRE (e.autosave().isEmpty());
    CHECK (e.continueIn (from.getParentDirectory().getChildFile ("original")).isEmpty());       // la misma: guardar
    REQUIRE (e.addMidiClip (keys, 96000, 48000) >= 0);
    REQUIRE (e.autosave().isEmpty());

    REQUIRE (studio::copyProjectFiles (from, to, {}).isEmpty());
    CHECK (! to.getChildFile ("project.xml").exists());
    CHECK (! to.getChildFile ("Copias de seguridad").exists());
    REQUIRE (e.continueIn (to).isEmpty());
    CHECK (e.getProjectFolder() == to && ! e.isDirty());
    CHECK (! from.getChildFile ("project.autosave.xml").exists());
    for (int t = 0; t < 2; ++t)
        for (const auto& c : e.getTrack (t).clips)
        {
            CHECK (e.getClip (c.clipId)->file.isAChildOf (to));
            CHECK (e.getClip (c.clipId)->file.existsAsFile());
        }
    CHECK (e.canUndo());                                // el historial sigue
    REQUIRE (e.openProject (to).isEmpty());
    CHECK (e.getTrack (0).clips.size() == 1 && e.getTrack (1).clips.size() == 2);
    REQUIRE (e.openProject (from).isEmpty());
    CHECK (e.getTrack (0).clips.size() == 1 && e.getTrack (1).clips.size() == 1);

    CHECK (studio::copyProjectFiles (from, to, {}).isNotEmpty());                               // ya existe
    CHECK (studio::copyProjectFiles (from, from.getChildFile ("dentro"), {}).isNotEmpty());     // dentro de sí mismo
    const auto cancelled = s.root.getChildFile ("cancelada");
    CHECK (studio::copyProjectFiles (from, cancelled, [] (double) { return false; }).isNotEmpty());
    CHECK (! cancelled.exists());
}

TEST_CASE ("Toma MIDI vacía: al volver a abrir el proyecto sigue ahí, con su largo")
{
    Studio s;
    auto& e = s.engine;
    const auto folder = s.root.getChildFile ("a");
    REQUIRE (e.newProject (folder, false).isEmpty());
    const int t = e.addTrack ("Teclas", studio::TrackSource::midi, 0, false);
    REQUIRE (e.addMidiClip (t, 48000, 96000) == 0);
    REQUIRE (e.saveProject().isEmpty());
    REQUIRE (e.openProject (folder).isEmpty());
    REQUIRE (e.getTrack (0).clips.size() == 1);
    CHECK (e.getTrack (0).clips[0].start == 48000);
    CHECK (std::abs (e.getTrack (0).clips[0].length - 96000) < 60);
}

TEST_CASE ("Estirar y transponer: cambia lo pedido y nada más")
{
    studio::ClipData data;
    data.setAudio (sine (440.0, 3.0));
    data.sampleRate = rate;
    studio::PlacedClip placed;
    placed.start = 1000;
    placed.offset = 24000;
    placed.length = 96000;
    placed.fadeIn = 480;
    placed.fadeOut = 960;
    placed.gainDb = -3.0f;
    const auto audio = studio::soundingAudio (data, placed);
    REQUIRE (audio.getNumSamples() == 96000);

    const auto longer = studio::stretchClip (audio, rate, placed, 1.5, 0.0);
    CHECK (longer.audio.getNumSamples() == 144000);
    CHECK (longer.placement.length == 144000 && longer.placement.offset == 0 && longer.placement.start == 1000);
    CHECK (longer.placement.fadeIn == 720 && longer.placement.fadeOut == 1440);
    CHECK (std::abs (longer.placement.gainDb + 3.0f) < 1.0e-6f);
    CHECK (std::abs (pitchOf (longer.audio) - 440.0) < 2.0);

    const auto higher = studio::stretchClip (audio, rate, placed, 1.0, 7.0);
    CHECK (higher.audio.getNumSamples() == 96000);
    CHECK (std::abs (pitchOf (higher.audio) - 440.0 * std::pow (2.0, 7.0 / 12.0)) < 4.0);
}
