#include "TestFramework.h"
#include "dsp/DrumSampler.h"
#include "dsp/DrumSynth.h"
#include "drums/DrumPattern.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

using namespace amt;
using namespace amt::drums;

TEST_CASE ("Caja de ritmos: sonidos sintetizados validos")
{
    for (int k = 0; k < static_cast<int> (dsp::KitStyle::count); ++k)
    {
        for (int s = 0; s < static_cast<int> (dsp::DrumSound::count); ++s)
        {
            const auto v = dsp::synthesiseDrum (static_cast<dsp::DrumSound> (s), static_cast<dsp::KitStyle> (k), 48000.0);
            CHECK (v.size() > 1000);
            float peak = 0.0f;
            bool finite = true;
            for (float x : v)
            {
                finite = finite && std::isfinite (x);
                peak = std::max (peak, std::abs (x));
            }
            CHECK (finite);
            CHECK_NEAR (peak, 0.9, 0.01);
            CHECK (std::abs (v.back()) < 1.0e-3f);   // termina en silencio
        }
    }
    // Determinista
    CHECK (dsp::synthesiseDrum (dsp::DrumSound::snare, dsp::KitStyle::tr909, 44100.0)
           == dsp::synthesiseDrum (dsp::DrumSound::snare, dsp::KitStyle::tr909, 44100.0));
    CHECK (dsp::generalMidiNote (dsp::DrumSound::kick) == 36);
    CHECK (dsp::chokeGroup (dsp::DrumSound::hatOpen) == dsp::chokeGroup (dsp::DrumSound::hatClosed));
}

TEST_CASE ("Caja de ritmos: el sampler toca, retrasa y corta el charles abierto")
{
    dsp::DrumSampleSet set;
    set.samples = { std::vector<float> (1000, 0.5f), std::vector<float> (1000, 0.5f) };
    set.chokeGroups = { 1, 1 };
    dsp::DrumSampler sampler;
    sampler.setSampleSet (&set);
    sampler.setLaneVolume (0, 1.0f);
    sampler.setLaneVolume (1, 1.0f);

    std::vector<float> l (256, 0.0f), r (256, 0.0f);
    sampler.trigger (0, 127, 100);
    sampler.render (l.data(), r.data(), 256);
    CHECK (l[99] == 0.0f);
    CHECK (l[100] > 0.4f);
    CHECK (sampler.activeVoices() == 1);

    // El carril 1 (mismo grupo) corta al 0 en unos 2 ms
    sampler.trigger (1, 127, 0);
    std::fill (l.begin(), l.end(), 0.0f);
    std::fill (r.begin(), r.end(), 0.0f);
    sampler.render (l.data(), r.data(), 256);
    CHECK (sampler.activeVoices() == 1);

    // Panorama a la izquierda
    sampler.reset();
    sampler.setLanePan (0, -1.0f);
    sampler.trigger (0, 127, 0);
    std::fill (l.begin(), l.end(), 0.0f);
    std::fill (r.begin(), r.end(), 0.0f);
    sampler.render (l.data(), r.data(), 256);
    CHECK (l[10] > 0.4f);
    CHECK (r[10] == 0.0f);
}

TEST_CASE ("Caja de ritmos: tiempos de los pasos, swing y compases irregulares")
{
    PatternShape s { 4, 4, 4, 1, 50 };
    CHECK (s.numSteps() == 16);
    CHECK_NEAR (s.lengthQuarters(), 4.0, 1e-12);
    CHECK_NEAR (s.stepTime (5), 1.25, 1e-12);

    s.swing = 75;                                   // el paso impar se retrasa medio paso
    CHECK_NEAR (s.stepTime (1), 0.25 + 0.125, 1e-12);
    CHECK_NEAR (s.stepTime (2), 0.5, 1e-12);

    PatternShape triplet { 4, 4, 3, 1, 70 };        // sin swing en rejillas de tresillo
    CHECK_NEAR (triplet.stepTime (1), 1.0 / 3.0, 1e-12);

    PatternShape sevenEight { 7, 8, 2, 1, 50 };
    CHECK (sevenEight.numSteps() == 14);
    CHECK_NEAR (sevenEight.lengthQuarters(), 3.5, 1e-12);

    PatternShape bad { 0, 5, 7, 20, 90 };
    CHECK (! bad.isValid());
    bad.clamp();
    CHECK (bad.isValid());
}

TEST_CASE ("Caja de ritmos: golpes en bloques sin perder ni repetir")
{
    Song song;
    auto& p = song.patterns[0];
    p.shape = { 4, 4, 4, 1, 50 };
    p.set (0, 0, 100);
    p.set (0, 8, 100);
    p.set (1, 4, 120);
    p.set (1, 12, 120);
    const auto segs = timeline (song);
    const auto shapes = shapesOf (song);

    // Recorrer 3 ciclos en trozos irregulares
    std::vector<double> times;
    double q = 0.0;
    const double chunks[] = { 0.1, 0.37, 0.05, 1.3, 0.21 };
    int k = 0;
    while (q < 12.0)
    {
        const double next = std::min (12.0, q + chunks[k++ % 5]);
        forEachHit (segs, song.lengthQuarters(), true, shapes, SongSteps { song }, q, next,
                    [&] (double t, int, int, double) { times.push_back (t); });
        q = next;
    }
    CHECK (times.size() == 12);
    std::sort (times.begin(), times.end());
    CHECK (std::adjacent_find (times.begin(), times.end()) == times.end());
    CHECK_NEAR (times[1], 1.0, 1e-12);
    CHECK_NEAR (times.back(), 11.0, 1e-12);

    // Silencio y solo
    song.lanes[1].mute = true;
    int count = 0;
    forEachHit (segs, 4.0, false, shapes, SongSteps { song }, 0.0, 4.0, [&] (double, int lane, int, double) { CHECK (lane == 0); ++count; });
    CHECK (count == 2);
    song.lanes[1].mute = false;
    song.lanes[1].solo = true;
    count = 0;
    forEachHit (segs, 4.0, false, shapes, SongSteps { song }, 0.0, 4.0, [&] (double, int lane, int, double) { CHECK (lane == 1); ++count; });
    CHECK (count == 2);
}

TEST_CASE ("Caja de ritmos: modo cancion con compases distintos")
{
    Song song;
    song.patterns[0].shape = { 4, 4, 4, 1, 50 };    // 4 negras
    song.patterns[1].shape = { 7, 8, 2, 1, 50 };    // 3,5 negras
    song.patterns[1].set (0, 0, 100);
    song.sequence = { { 0, 2 }, { 1, 1 } };
    song.songMode = true;
    const auto segs = timeline (song);
    CHECK (segs.size() == 3);
    CHECK_NEAR (song.lengthQuarters(), 11.5, 1e-12);
    CHECK_NEAR (segs[2].start, 8.0, 1e-12);

    std::vector<double> hits;
    forEachHit (segs, song.lengthQuarters(), false, shapesOf (song), SongSteps { song }, 0.0, 30.0,
                [&] (double t, int, int, double) { hits.push_back (t); });
    CHECK (hits.size() == 1);
    CHECK_NEAR (hits[0], 8.0, 1e-12);

    // Sin bucle no hay más golpes después del final
    hits.clear();
    forEachHit (segs, song.lengthQuarters(), false, shapesOf (song), SongSteps { song }, 11.5, 40.0,
                [&] (double t, int, int, double) { hits.push_back (t); });
    CHECK (hits.empty());

    // Entrada inválida en la secuencia: se ignora
    song.sequence.push_back ({ 99, 1 });
    CHECK (timeline (song).size() == 3);
}

TEST_CASE ("Caja de ritmos: cambiar la forma conserva los golpes")
{
    Pattern p;
    p.shape = { 4, 4, 2, 1, 50 };     // corcheas
    p.set (0, 1, 100);                // segunda corchea = 0,5 negras
    p.set (0, 7, 90);
    p.reshape ({ 4, 4, 4, 1, 50 });   // semicorcheas
    CHECK (p.get (0, 2) == 100);
    CHECK (p.get (0, 14) == 90);
    p.reshape ({ 3, 4, 4, 1, 50 });   // 3/4: el golpe a 3,5 negras queda fuera
    CHECK (p.get (0, 2) == 100);
    CHECK (p.get (0, 14) == 0);
    CHECK (nextVelocity (0) == velocityNormal);
    CHECK (nextVelocity (velocityGhost) == 0);
}

TEST_CASE ("Caja de ritmos: ritmos de fabrica")
{
    std::set<std::string> names;
    for (const auto& preset : rhythmPresets())
    {
        CHECK (names.insert (preset.name).second);
        CHECK (preset.shape.isValid());
        CHECK (preset.tempo >= 40.0 && preset.tempo <= 240.0);
        for (const auto& [note, text] : preset.lines)
        {
            CHECK (static_cast<int> (std::strlen (text)) == preset.shape.numSteps());
            CHECK (dsp::soundForGeneralMidiNote (note).has_value());
        }

        // Todas las notas acaban en un carril (se añaden los que faltan)
        auto lanes = Song::defaultLanes();
        Pattern p;
        applyPreset (preset, lanes, p);
        CHECK (p.shape == preset.shape);
        for (const auto& [note, text] : preset.lines)
        {
            const auto it = std::find_if (lanes.begin(), lanes.end(), [note = note] (const Lane& l) { return l.note == note; });
            CHECK (it != lanes.end());
            if (it != lanes.end())
            {
                const int lane = static_cast<int> (it - lanes.begin());
                for (int s = 0; s < preset.shape.numSteps(); ++s)
                    CHECK ((p.get (lane, s) > 0) == (text[s] != '.'));
            }
        }
    }
    CHECK (rhythmPresets().size() >= 40);

    // Con los 16 carriles ocupados no se añade ninguno
    auto full = Song::defaultLanes();
    while (full.size() < static_cast<size_t> (maxLanes))
        full.push_back (Lane { "x", 0, 100 + static_cast<int> (full.size()) });
    Pattern q;
    CHECK (! applyPreset (rhythmPresets()[9], full, q));   // Motown usa la pandereta
    CHECK (full.size() == static_cast<size_t> (maxLanes));
}

TEST_CASE ("Caja de ritmos: archivo MIDI")
{
    Song song;
    song.tempo = 120.0;
    song.patterns[0].shape = { 4, 4, 4, 1, 50 };
    song.patterns[0].set (0, 0, 100);
    song.patterns[0].set (1, 4, 127);
    const auto midi = writeMidiFile (song, 2);

    CHECK (midi.size() > 30);
    CHECK (std::memcmp (midi.data(), "MThd", 4) == 0);
    CHECK (midi[9] == 0 && midi[11] == 1);                     // tipo 0, una pista
    CHECK (((midi[12] << 8) | midi[13]) == 480);
    CHECK (std::memcmp (midi.data() + 14, "MTrk", 4) == 0);
    const auto trackLen = static_cast<size_t> ((midi[18] << 24) | (midi[19] << 16) | (midi[20] << 8) | midi[21]);
    CHECK (trackLen + 22 == midi.size());

    int noteOns = 0, noteOffs = 0;
    for (size_t i = 22; i + 2 < midi.size(); ++i)
    {
        if (midi[i] == 0x99 && midi[i + 2] > 0) ++noteOns;
        if (midi[i] == 0x89) ++noteOffs;
    }
    CHECK (noteOns == 4);                                       // 2 golpes × 2 repeticiones
    CHECK (noteOffs == 4);
    // La segunda repetición va detrás de la primera: el doble de repeticiones, el doble de pasos ocupados
    std::vector<long> kicks;
    long tick = 0;
    for (size_t i = 22; i < midi.size();)
    {
        long delta = 0;
        while ((midi[i] & 0x80) != 0) delta = (delta << 7) | (midi[i++] & 0x7f);
        delta = (delta << 7) | midi[i++];
        tick += delta;
        if (midi[i] == 0xff) { i += 3u + midi[i + 2]; continue; }
        if (midi[i] == 0x99 && midi[i + 2] == 100) kicks.push_back (tick);
        i += (midi[i] & 0xf0) == 0xc0 ? 2 : 3;
    }
    REQUIRE (kicks.size() == 2);
    CHECK (kicks[1] - kicks[0] == 4 * 480);                     // un compás de 4/4
    // Tempo: 500000 µs por negra
    bool tempoFound = false;
    for (size_t i = 22; i + 5 < midi.size(); ++i)
        if (midi[i] == 0xff && midi[i + 1] == 0x51 && midi[i + 3] == 0x07 && midi[i + 4] == 0xa1 && midi[i + 5] == 0x20)
            tempoFound = true;
    CHECK (tempoFound);
    CHECK (midi[midi.size() - 3] == 0xff && midi[midi.size() - 2] == 0x2f);
}
