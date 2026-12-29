// Las tomas de audio siguen al tempo: se estiran desde la original, se deshace, se guarda y no deja archivos sueltos.
#include "TestFramework.h"
#include "studio/StudioEngine.h"

#include <algorithm>
#include <cmath>

using namespace amt;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;

    struct Song
    {
        studio::StudioEngine st;
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-pruebas-tempo").getNonexistentSibling();

        Song()
        {
            st.prepare (rate, block, 0, 0);
            CHECK (st.newProject (folder, false).isEmpty());
            st.setTempo (120.0);
        }
        ~Song()
        {
            st.closeProject();
            folder.deleteRecursively();
        }

        /** Un golpe por pulso a 120 (cada 0,5 s), en la posición dada. */
        int addLoop (double seconds, std::int64_t position)
        {
            juce::AudioBuffer<float> b (1, static_cast<int> (seconds * rate));
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const int into = i % 24000;
                b.setSample (0, i, static_cast<float> (0.7 * std::exp (-into / 2000.0) * std::sin (into * 0.12)));
            }
            const auto file = folder.getChildFile ("bucle.wav").getNonexistentSibling();
            CHECK (studio::writeWav (file, b, rate, true).isEmpty());
            const int t = st.addTrack ("Bucle", studio::TrackSource::none, 0, false);
            CHECK (st.importAudio (t, file, position).isEmpty());
            return t;
        }
        juce::String tempo (double bpm)
        {
            const auto map = st.getTempoMap().withInitial (bpm, st.getBeatsPerBar());
            studio::StudioEngine::TempoAudioPlan plan;
            if (auto e = st.planTempoAudio (map, plan); e.isNotEmpty())
                return e;
            if (auto e = studio::StudioEngine::renderTempoAudio (plan, {}); e.isNotEmpty())
                return e;
            return st.setTempoMap (map, "Tempo", std::move (plan));
        }
        const studio::TrackClip& clip (int track, int k = 0) const { return st.getTrack (track).clips[static_cast<size_t> (k)]; }
        const float* audio (int track, int k = 0) const { return st.getClip (clip (track, k).clipId)->memory->getReadPointer (0); }
        int files() const { return folder.getChildFile ("Audio").getNumberOfChildFiles (juce::File::findFiles, "*.wav"); }
    };

    /** Muestra del golpe más fuerte cerca de 'around'. */
    std::int64_t hitNear (const float* x, std::int64_t length, std::int64_t around)
    {
        std::int64_t best = around;
        float peak = 0.0f;
        for (auto i = std::max<std::int64_t> (0, around - 6000); i < std::min (length, around + 6000); ++i)
            if (std::abs (x[i]) > peak)
            {
                peak = std::abs (x[i]);
                best = i;
            }
        return best;
    }
}

TEST_CASE ("Al cambiar el tempo, el audio se estira y cada golpe sigue en su pulso")
{
    Song s;
    const int t = s.addLoop (8.0, 48000);           // empieza en el pulso 2
    CHECK (s.tempo (150.0).isEmpty());
    REQUIRE (s.clip (t).start == 38400);            // el pulso 2 a 150
    REQUIRE (s.clip (t).length == 307200);          // 16 pulsos
    for (int beat = 1; beat < 15; ++beat)
        CHECK (std::abs (hitNear (s.audio (t), s.clip (t).length, beat * 19200) - beat * 19200) < 500);
}

TEST_CASE ("Volver al tempo de antes devuelve la toma original, sin pérdida ni archivos de más")
{
    Song s;
    const int t = s.addLoop (4.0, 0);
    const int original = s.clip (t).clipId;
    const int before = s.files();
    for (double bpm : { 90.0, 133.0, 171.0, 100.0 })
        CHECK (s.tempo (bpm).isEmpty());
    REQUIRE (s.files() == before + 1);              // solo lo estirado para el tempo de ahora
    REQUIRE (std::abs (s.st.getClip (s.clip (t).clipId)->stretchRatio - 1.2) < 1.0e-6);
    CHECK (s.tempo (120.0).isEmpty());
    REQUIRE (s.clip (t).clipId == original);
    REQUIRE (s.clip (t).length == 192000);
    REQUIRE (s.files() == before);
}

TEST_CASE ("Trozos de una toma: comparten el audio estirado y conservan su recorte y sus fundidos")
{
    Song s;
    const int t = s.addLoop (8.0, 0);
    CHECK (s.st.splitClip (t, 0, 96000));
    auto edit = s.clip (t, 1);
    edit.fadeOut = 12000;
    s.st.setClipEdit (t, 1, edit, "Fundido");
    CHECK (s.tempo (60.0).isEmpty());
    REQUIRE (s.clip (t, 0).clipId == s.clip (t, 1).clipId);
    REQUIRE (s.clip (t, 1).start == 192000);
    REQUIRE (s.clip (t, 1).offset == 192000);
    REQUIRE (s.clip (t, 1).fadeOut == 24000);
}

TEST_CASE ("El tempo del audio se deshace de una vez y sobrevive a guardar y abrir")
{
    Song s;
    const int t = s.addLoop (4.0, 0);
    CHECK (s.tempo (100.0).isEmpty());
    CHECK (s.st.saveProject().isEmpty());
    juce::Thread::sleep (1100);                      // otro paso de deshacer
    CHECK (s.tempo (80.0).isEmpty());
    const auto stretched = s.st.getClip (s.clip (t).clipId)->file;
    CHECK (s.st.undo());
    REQUIRE (s.clip (t).length == 230400);
    CHECK (std::abs (s.st.getTempo() - 100.0) < 1.0e-9);
    CHECK (s.st.redo());
    REQUIRE (s.clip (t).length == 288000);
    CHECK (s.st.saveProject().isEmpty());
    CHECK (stretched.existsAsFile());
    CHECK (s.st.openProject (s.folder).isEmpty());
    const auto data = s.st.getClip (s.clip (t).clipId);
    CHECK (std::abs (data->stretchRatio - 1.5) < 1.0e-6);
    CHECK (data->stretchSource.existsAsFile());
    // Sigue partiendo de la original
    CHECK (s.tempo (120.0).isEmpty());
    REQUIRE (s.clip (t).length == 192000);
    CHECK (s.st.getClip (s.clip (t).clipId)->file == data->stretchSource);
}

TEST_CASE ("Deshacer hasta un tempo cuyo archivo ya se había quitado lo vuelve a escribir al guardar")
{
    Song s;
    const int t = s.addLoop (2.0, 0);
    CHECK (s.tempo (100.0).isEmpty());
    juce::Thread::sleep (1100);
    CHECK (s.tempo (90.0).isEmpty());
    CHECK (s.st.undo());
    const auto file = s.st.getClip (s.clip (t).clipId)->file;
    CHECK (! file.existsAsFile());
    CHECK (s.st.saveProject().isEmpty());
    CHECK (file.existsAsFile());
    CHECK (s.st.openProject (s.folder).isEmpty());
    REQUIRE (s.st.getTrack (t).clips.size() == 1);
    REQUIRE (s.clip (t).length == 115200);
}

TEST_CASE ("Una pista que no sigue al tempo se queda como está, y lo imposible se dice")
{
    Song s;
    const int a = s.addLoop (2.0, 0), b = s.addLoop (2.0, 0);
    s.st.setTrackFollowsTempo (a, false);
    CHECK (s.tempo (60.0).isEmpty());
    REQUIRE (s.clip (a).length == 96000);
    REQUIRE (s.clip (b).length == 192000);
    CHECK (s.st.saveProject().isEmpty());
    CHECK (s.st.openProject (s.folder).isEmpty());
    CHECK (! s.st.getTrack (a).followTempo);
    CHECK (s.tempo (300.0).isEmpty());
    CHECK (s.st.getTrack (b).clips[0].length == 38400);
    // Un plan viejo no se aplica sobre otra canción
    const auto map = s.st.getTempoMap().withInitial (200.0, 4);
    studio::StudioEngine::TempoAudioPlan plan;
    CHECK (s.st.planTempoAudio (map, plan).isEmpty());
    CHECK (studio::StudioEngine::renderTempoAudio (plan, {}).isEmpty());
    s.st.moveClip (b, 0, 5000);
    CHECK (s.st.setTempoMap (map, "Tempo", std::move (plan)).isNotEmpty());
    CHECK (std::abs (s.st.getTempo() - 300.0) < 1.0e-9);
}

TEST_CASE ("Un cambio de tempo a mitad estira cada trozo según su sitio")
{
    Song s;
    const int t = s.addLoop (8.0, 0);
    CHECK (s.st.splitClip (t, 0, 192000));          // dos trozos de 2 compases
    const studio::TempoMap map (120.0, 4, { { 3, 60.0, 4 } });
    studio::StudioEngine::TempoAudioPlan plan;
    CHECK (s.st.planTempoAudio (map, plan).isEmpty());
    CHECK (studio::StudioEngine::renderTempoAudio (plan, {}).isEmpty());
    CHECK (s.st.setTempoMap (map, "Tempo", std::move (plan)).isEmpty());
    REQUIRE (s.clip (t, 0).length == 192000);
    REQUIRE (s.clip (t, 1).start == 192000);
    REQUIRE (s.clip (t, 1).length == 384000);
}

TEST_CASE ("La caja de ritmos solo acompaña al estudio mientras se graba en una pista")
{
    Song s;
    const int t = s.st.addTrack ("Ritmo", studio::TrackSource::drums, 0, false);
    s.st.setCountInBars (0);
    float l[block] {}, r[block] {};
    float* out[] { l, r };
    const auto recordsDrums = [&]
    {
        bool any = false;
        for (int i = 0; i < 4; ++i)
        {
            any = s.st.beginBlock (block).recordsDrums;
            s.st.process (nullptr, 0, { l, r, l, r, nullptr }, out, 2, block);
        }
        return any;
    };
    s.st.play();
    CHECK (! recordsDrums());
    s.st.stop();
    recordsDrums();
    s.st.getControls (t).armed.store (true);
    s.st.play();
    CHECK (! recordsDrums());                        // armada, pero solo se reproduce
    s.st.stop();
    recordsDrums();
    CHECK (s.st.record().isEmpty());
    CHECK (recordsDrums());
    s.st.stop();
    CHECK (! recordsDrums());
}
