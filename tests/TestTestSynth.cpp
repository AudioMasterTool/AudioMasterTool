#include "TestFramework.h"
#include "dsp/PitchDetector.h"
#include "dsp/TestSynth.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace amt::dsp;

namespace
{
    float peakOf (const std::vector<float>& v)
    {
        float p = 0.0f;
        for (float x : v)
            p = std::max (p, std::abs (x));
        return p;
    }
}

TEST_CASE ("TestSynth: silencio, nota y liberacion")
{
    TestSynth s;
    s.prepare (48000.0);

    std::vector<float> l (4800, 0.0f), r (4800, 0.0f);
    s.render (l.data(), r.data(), 4800);
    CHECK (peakOf (l) == 0.0f);

    s.noteOn (60, 0.8f);
    CHECK (s.activeVoiceCount() == 1);
    s.render (l.data(), r.data(), 4800);
    CHECK (peakOf (l) > 0.01f);
    CHECK (peakOf (l) <= 1.0f);

    s.noteOff (60);
    for (int i = 0; i < 20; ++i)     // 2 s: la liberación dura 0,35 s
    {
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        s.render (l.data(), r.data(), 4800);
    }
    CHECK (s.activeVoiceCount() == 0);
    CHECK (peakOf (l) < 1.0e-3f);
}

TEST_CASE ("TestSynth: afinacion del La4")
{
    TestSynth s;
    s.prepare (48000.0);
    s.noteOn (69, 0.3f);

    std::vector<float> l (8192, 0.0f), r (8192, 0.0f);
    s.render (l.data(), r.data(), 4096);   // descarta el ataque
    std::fill (l.begin(), l.end(), 0.0f);
    std::fill (r.begin(), r.end(), 0.0f);
    s.render (l.data(), r.data(), 8192);

    std::vector<float> mono (8192);
    for (size_t i = 0; i < mono.size(); ++i)
        mono[i] = l[i] + r[i];

    PitchDetector detector;
    detector.prepare (48000.0, 60.0, 1500.0);
    CHECK (detector.getWindowSize() <= 8192);
    const auto result = detector.process (mono.data() + (8192 - detector.getWindowSize()));
    CHECK (result.valid);
    CHECK_NEAR (result.frequency, 440.0, 2.0);
}

TEST_CASE ("TestSynth: pedal de sustain, robo de voces y corte")
{
    TestSynth s;
    s.prepare (44100.0);
    std::vector<float> l (512, 0.0f), r (512, 0.0f);

    s.setSustain (true);
    s.noteOn (64, 1.0f);
    s.noteOff (64);
    s.render (l.data(), r.data(), 512);
    CHECK (s.activeVoiceCount() == 1);    // retenida por el pedal

    for (int n = 0; n < TestSynth::maxVoices + 6; ++n)
        s.noteOn (30 + n, 0.5f);
    CHECK (s.activeVoiceCount() == TestSynth::maxVoices);

    s.setSustain (false);
    s.allSoundOff();
    CHECK (s.activeVoiceCount() == 0);

    s.noteOn (200, 1.0f);                 // fuera de rango: se ignora
    s.noteOn (60, 0.0f);                  // velocidad 0 = note off
    CHECK (s.activeVoiceCount() == 0);
}
