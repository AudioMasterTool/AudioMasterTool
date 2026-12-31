#include "TestFramework.h"

#include "core/SystemAudio.h"
#include "studio/StudioEngine.h"

#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

using namespace amt;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 256;

    struct Song
    {
        studio::StudioEngine st;
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-pruebas-ordenador").getNonexistentSibling();
        std::int64_t time = 0;

        Song()
        {
            st.prepare (rate, block, 480, 480);
            ok = st.newProject (folder).isEmpty();
            st.setClickEnabled (false);
            st.setCountInBars (0);
        }
        ~Song() { folder.deleteRecursively(); }

        /** El ordenador suena a 'system' y por la entrada llega otra cosa. */
        float run (int blocks, float system)
        {
            std::vector<float> l (block), r (block), sl (block, system), sr (block, -system), in (block, 0.9f);
            float* outputs[2] = { l.data(), r.data() };
            const float* inputs[1] = { in.data() };
            float peak = 0.0f;
            for (int b = 0; b < blocks; ++b)
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                st.beginBlock (block);
                studio::StudioEngine::LiveSources live;
                live.systemLeft = sl.data();
                live.systemRight = sr.data();
                live.systemLatency = 100;
                st.process (inputs, 1, live, outputs, 2, block);
                for (const float v : l)
                    peak = std::max (peak, std::abs (v));
            }
            return peak;
        }
        bool ok = false;
    };
}

TEST_CASE ("Audio del ordenador: la pista graba eso y solo eso, y no lo repite por los altavoces")
{
    Song s;
    REQUIRE (s.ok);
    const int track = s.st.addTrack ("Vídeo", studio::TrackSource::system, 0, false);
    REQUIRE (track >= 0);
    CHECK (! s.st.wantsSystemAudio());
    s.st.getControls (track).armed.store (true);
    s.st.getControls (track).monitor.store (true);
    CHECK (s.st.wantsSystemAudio());
    s.run (4, 0.3f);
    REQUIRE (s.st.record().isEmpty());
    CHECK (s.run (400, 0.3f) == 0.0f);
    s.st.stop();
    s.st.completeRecording (true);
    REQUIRE (s.st.getTrack (track).clips.size() == 1);
    const auto clip = s.st.getClip (s.st.getTrack (track).clips[0].clipId);
    REQUIRE (clip != nullptr);
    const auto audio = clip->samples();
    REQUIRE (audio != nullptr && audio->getNumChannels() == 2 && audio->getNumSamples() > 48000);
    CHECK_NEAR (audio->getSample (0, 24000), 0.3, 1.0e-4);
    CHECK_NEAR (audio->getSample (1, 24000), -0.3, 1.0e-4);

    // Se guarda y se vuelve a abrir como lo que es
    REQUIRE (s.st.saveProject().isEmpty());
    s.st.openProject (s.folder);
    CHECK (s.st.getTrack (track).source == studio::TrackSource::system);
}

TEST_CASE ("Grabar: parar al momento no deja una toma que no se ve")
{
    Song s;
    REQUIRE (s.ok);
    const int track = s.st.addTrack ("Voz", studio::TrackSource::input, 0, false);
    s.st.getControls (track).armed.store (true);
    REQUIRE (s.st.record().isEmpty());
    s.run (3, 0.0f);
    s.st.stop();
    s.st.completeRecording (true);
    CHECK (s.st.getTrack (track).clips.empty());
    CHECK (s.folder.getChildFile ("Audio").getNumberOfChildFiles (juce::File::findFiles) == 0);
}

TEST_CASE ("Tomas MIDI: se alargan por el final y se deshace")
{
    Song s;
    REQUIRE (s.ok);
    const int track = s.st.addTrack ("midi", studio::TrackSource::midi, 0, false);
    REQUIRE (s.st.addMidiClip (track, 0, 48000) == 0);
    auto wanted = s.st.getTrack (track).clips[0];
    wanted.length = 192000;
    s.st.setClipEdit (track, 0, wanted, "Recortar toma");
    CHECK (s.st.getTrack (track).clips[0].length == 192000);
    CHECK (s.st.getClipSourceLength (s.st.getTrack (track).clips[0].clipId) == 192000);
    REQUIRE (s.st.undo());
    CHECK (s.st.getTrack (track).clips[0].length == 48000);

    // Una recortada: la nota que se pone fuera la abre hasta que se oiga
    REQUIRE (s.st.redo());
    wanted = s.st.getTrack (track).clips[0];
    wanted.start = wanted.offset = 48000;
    wanted.length = 48000;
    s.st.setClipEdit (track, 0, wanted, "Recortar toma");
    studio::MidiSequence seq;
    seq.length = 4.0;
    seq.notes = { { 0.5, 0.2, 60, 100 }, { 2.5, 0.2, 62, 100 } };
    REQUIRE (s.st.replaceClipMidi (track, s.st.getTrack (track).clips[0].clipId, seq, "nota", nullptr, juce::Range<double> (0.5, 3.0)).isEmpty());
    const auto& open = s.st.getTrack (track).clips[0];
    CHECK (open.start == 24000 && open.offset == 24000 && open.end() == 144000);
}

TEST_CASE ("Tomas MIDI: cambiar las notas de una copia no cambia la otra")
{
    Song s;
    REQUIRE (s.ok);
    const int track = s.st.addTrack ("midi", studio::TrackSource::midi, 0, false);
    REQUIRE (s.st.addMidiClip (track, 0, 48000) == 0);
    REQUIRE (s.st.ripplePaste (s.st.copyClips ({ s.st.getTrack (track).clips[0].uid }), track, 96000, studio::StudioEngine::Ripple::off, "Copiar toma"));
    REQUIRE (s.st.getTrack (track).clips.size() == 2);
    const auto first = s.st.getTrack (track).clips[0], second = s.st.getTrack (track).clips[1];
    REQUIRE (first.uid != second.uid);
    studio::MidiSequence seq;
    seq.length = 1.0;
    seq.notes = { { 0.0, 0.5, 60, 100 } };
    int id = 0;
    REQUIRE (s.st.replaceClipMidi (track, second.clipId, seq, "nota", &id, {}, second.uid).isEmpty());
    CHECK (s.st.getTrack (track).clips[0].clipId == first.clipId);
    CHECK (s.st.getClip (first.clipId)->midi->notes.empty());
    CHECK (s.st.getTrack (track).clips[1].clipId == id);
    CHECK (s.st.getClip (id)->midi->notes.size() == 1);
}

TEST_CASE ("Audio del ordenador: la captura de Windows se abre y se cierra")
{
    SystemAudio system;
    if (! SystemAudio::isSupported())
    {
        system.start (rate, block);
        juce::Thread::sleep (100);
        CHECK (! system.isRunning());
        CHECK (system.getError().isNotEmpty());
        return;
    }
    system.start (rate, block);
    for (int i = 0; i < 60 && ! system.isRunning() && system.getError().isEmpty(); ++i)
        juce::Thread::sleep (100);
    juce::Thread::sleep (500);
    // Sin tarjeta de sonido (una máquina de pruebas) puede no abrirse, pero entonces dice por qué
    std::printf ("  captura: %s, %lld muestras. %s\n", system.isRunning() ? "abierta" : "cerrada", static_cast<long long> (system.getCaptured()), system.getError().toRawUTF8());
    CHECK (system.isRunning() || system.getError().isNotEmpty());
    std::vector<float> l (block), r (block);
    system.read (l.data(), r.data(), block);
    system.stop();
    CHECK (! system.isRunning());
}
