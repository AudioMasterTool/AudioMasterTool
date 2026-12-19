#include "TestFramework.h"
#include "dsp/TapTempo.h"

using namespace amt::dsp;

TEST_CASE ("TapTempo: pulsaciones regulares a 0.5 s = 120 BPM")
{
    TapTempo t;
    CHECK (! t.tap (10.0).has_value());
    auto bpm = t.tap (10.5);
    CHECK (bpm.has_value());
    CHECK_NEAR (*bpm, 120.0, 1e-9);
    bpm = t.tap (11.0);
    CHECK_NEAR (*bpm, 120.0, 1e-9);
}

TEST_CASE ("TapTempo: promedia los ultimos intervalos")
{
    TapTempo t;
    double now = 0.0;
    t.tap (now);
    for (int i = 0; i < 10; ++i)
        t.tap (now += 1.0);       // 60 BPM
    std::optional<double> bpm;
    for (int i = 0; i < 4; ++i)
        bpm = t.tap (now += 0.5); // 120 BPM: tras 4 intervalos solo cuentan estos
    CHECK_NEAR (*bpm, 120.0, 1e-9);
}

TEST_CASE ("TapTempo: se reinicia tras una pausa larga y respeta limites")
{
    TapTempo t;
    t.tap (0.0);
    t.tap (0.5);
    CHECK (! t.tap (10.0).has_value());

    TapTempo fast;
    fast.tap (0.0);
    CHECK_NEAR (*fast.tap (0.05), TapTempo::maxBpm, 1e-9);
}
