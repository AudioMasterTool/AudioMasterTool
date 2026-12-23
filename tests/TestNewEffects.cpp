#include "TestFramework.h"
#include "dsp/MixMeter.h"
#include "dsp/fx/Effect.h"

#include <cmath>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace amt::dsp;
using namespace amt::dsp::fx;

namespace
{
    constexpr double sr = 48000.0;

    std::vector<float> sine (double hz, double seconds, float level)
    {
        std::vector<float> v (static_cast<size_t> (seconds * sr));
        for (size_t i = 0; i < v.size(); ++i)
            v[i] = level * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / sr));
        return v;
    }

    double levelDb (const std::vector<float>& v, size_t from, size_t to)
    {
        double sum = 0.0;
        for (size_t i = from; i < to; ++i)
            sum += static_cast<double> (v[i]) * v[i];
        return 10.0 * std::log10 (sum / static_cast<double> (to - from) + 1.0e-20);
    }

    void set (Effect& fx, const char* id, float value) { fx.setParam (fx.paramIndex (id), value); }

    void run (Effect& fx, std::vector<float>& l, std::vector<float>& r)
    {
        for (size_t pos = 0; pos < l.size(); pos += 256)
            fx.process (l.data() + pos, r.data() + pos, static_cast<int> (std::min<size_t> (256, l.size() - pos)));
    }

    /** Lo que cambia un tono estacionario al pasar por el efecto (dB). */
    double change (Effect& fx, double hz, float level, float rightSign = 1.0f)
    {
        fx.reset();
        auto l = sine (hz, 1.0, level), r = l;
        for (auto& x : r) x *= rightSign;
        const double before = levelDb (l, 24000, 48000);
        run (fx, l, r);
        return levelDb (l, 24000, 48000) - before;
    }

    /** Muestra del primer eco de un impulso, a partir de 'from'. */
    size_t echo (Effect& fx, size_t from)
    {
        std::vector<float> l (96000), r (96000);
        l[0] = r[0] = 1.0f;
        run (fx, l, r);
        size_t best = from;
        for (size_t i = from; i < l.size(); ++i)
            if (std::abs (l[i]) > std::abs (l[best]))
                best = i;
        return best;
    }
}

TEST_CASE ("Efectos: el delay al tempo dura su figura y sigue los cambios de tempo")
{
    for (const auto& [bpm, expected] : { std::pair (120.0, 0.375), std::pair (90.0, 0.5) })
    {
        auto fx = createEffect ("delay");
        fx->prepare (sr, 512);
        const auto& choices = fx->descriptor().params[static_cast<size_t> (fx->paramIndex ("sync"))].choices;
        int figure = -1;
        for (size_t i = 0; i < choices.size(); ++i)
            if (std::string (choices[i]) == "1/8.")
                figure = static_cast<int> (i);
        CHECK (figure > 0);
        set (*fx, "sync", static_cast<float> (figure));
        set (*fx, "feedback", 0.0f);
        set (*fx, "mix", 1.0f);
        fx->setTransport (bpm, 0.0);
        fx->reset();
        CHECK_NEAR (static_cast<double> (echo (*fx, 1000)) / sr, expected, 0.002);
    }
}

TEST_CASE ("Efectos: el tremolo al tempo empieza su vuelta en el pulso")
{
    auto fx = createEffect ("tremolo");
    fx->prepare (sr, 512);
    set (*fx, "depth", 1.0f);
    const auto& choices = fx->descriptor().params[static_cast<size_t> (fx->paramIndex ("sync"))].choices;
    for (size_t i = 0; i < choices.size(); ++i)
        if (std::string (choices[i]) == "1/4")
            set (*fx, "sync", static_cast<float> (i));
    // La misma vuelta suena igual empiece donde empiece la canción
    const auto play = [&] (double beat)
    {
        fx->reset();
        std::vector<float> l (72000, 0.5f), r (72000, 0.5f);
        for (size_t pos = 0; pos < l.size(); pos += 256)
        {
            fx->setTransport (120.0, beat + static_cast<double> (pos) / sr * 2.0);
            fx->process (l.data() + pos, r.data() + pos, static_cast<int> (std::min<size_t> (256, l.size() - pos)));
        }
        return l;
    };
    const auto a = play (8.0), b = play (33.0);
    double worst = 0.0, deepest = 1.0;
    for (size_t i = 12000; i < a.size(); ++i)
    {
        worst = std::max (worst, static_cast<double> (std::abs (a[i] - b[i])));
        deepest = std::min (deepest, static_cast<double> (a[i]));
    }
    CHECK (worst < 0.01);
    CHECK (deepest < 0.1);
}

TEST_CASE ("Efectos: la reverb dura lo que se le pide, espera el retardo previo y quita graves")
{
    for (const double wanted : { 1.0, 3.0 })
    {
        auto fx = createEffect ("reverb");
        fx->prepare (sr, 512);
        set (*fx, "decay", static_cast<float> (wanted));
        set (*fx, "damping", 0.0f);
        set (*fx, "wetOnly", 1.0f);
        std::vector<float> l (static_cast<size_t> (sr * 4.0)), r (l.size());
        std::mt19937 rng (3);
        std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
        for (size_t i = 0; i < 24000; ++i) l[i] = r[i] = dist (rng);
        run (*fx, l, r);
        // Caída medida en medio segundo largo, después de que pare el sonido
        const double span = 0.6 * wanted;
        const auto at = [] (double s) { return static_cast<size_t> (s * sr); };
        const double drop = levelDb (l, at (0.7), at (0.8)) - levelDb (l, at (0.7 + span), at (0.8 + span));
        CHECK_NEAR (60.0 * span / drop, wanted, wanted * 0.15);
    }
    auto fx = createEffect ("reverb");
    fx->prepare (sr, 512);
    set (*fx, "wetOnly", 1.0f);
    set (*fx, "predelay", 100.0f);
    std::vector<float> l (24000), r (24000);
    l[0] = r[0] = 1.0f;
    run (*fx, l, r);
    CHECK (levelDb (l, 0, 4700) < -120.0);
    CHECK (levelDb (l, 4800, 24000) > -90.0);

    const auto wetAt = [] (float cut)
    {
        auto reverb = createEffect ("reverb");
        reverb->prepare (sr, 512);
        set (*reverb, "wetOnly", 1.0f);
        set (*reverb, "lowCut", cut);
        auto a = sine (60.0, 1.0, 0.5f), b = a;
        run (*reverb, a, b);
        return levelDb (a, 24000, 48000);
    };
    CHECK (wetAt (400.0f) < wetAt (20.0f) - 15.0);
}

TEST_CASE ("Efectos: compresor con mezcla en paralelo, codo y detección sin graves")
{
    auto fx = createEffect ("compressor");
    fx->prepare (sr, 512);
    set (*fx, "makeup", 0.0f);
    set (*fx, "threshold", -30.0f);
    set (*fx, "ratio", 8.0f);
    const double full = change (*fx, 60.0, 0.5f);
    CHECK (full < -10.0);
    set (*fx, "mix", 0.0f);
    CHECK_NEAR (change (*fx, 60.0, 0.5f), 0.0, 0.05);
    set (*fx, "mix", 0.5f);
    const double half = change (*fx, 60.0, 0.5f);
    CHECK (half > full + 3.0 && half < -1.0);
    set (*fx, "mix", 1.0f);
    set (*fx, "keyLowCut", 400.0f);              // el bombo deja de mandar
    CHECK (change (*fx, 60.0, 0.5f) > full + 10.0);
    CHECK (change (*fx, 3000.0, 0.5f) < -10.0);

    // Con codo, un sonido justo en el umbral ya baja un poco
    set (*fx, "keyLowCut", 20.0f);
    set (*fx, "threshold", -9.0f);
    const double hard = change (*fx, 1000.0, 0.30f);
    set (*fx, "knee", 24.0f);
    CHECK (change (*fx, 1000.0, 0.30f) < hard - 0.5);
}

TEST_CASE ("Efectos: el multibanda sin comprimir no colorea y cada banda va por su lado")
{
    auto fx = createEffect ("multiband");
    fx->prepare (sr, 512);
    for (const auto* id : { "lowRatio", "midRatio", "highRatio" })
        set (*fx, id, 1.0f);
    for (const double hz : { 40.0, 150.0, 700.0, 3000.0, 9000.0 })
        CHECK_NEAR (change (*fx, hz, 0.5f), 0.0, 0.05);
    set (*fx, "lowRatio", 10.0f);
    set (*fx, "lowThreshold", -40.0f);
    CHECK (change (*fx, 50.0, 0.5f) < -15.0);
    CHECK_NEAR (change (*fx, 5000.0, 0.5f), 0.0, 0.1);
}

TEST_CASE ("Efectos: el ecualizador dinámico solo actúa cuando su zona suena fuerte")
{
    auto fx = createEffect ("dyneq");
    fx->prepare (sr, 512);
    CHECK_NEAR (change (*fx, 300.0, 0.7f), 0.0, 0.01);      // recién puesto no hace nada
    set (*fx, "aRange", -12.0f);
    set (*fx, "aThreshold", -30.0f);
    CHECK_NEAR (change (*fx, 300.0, 0.01f), 0.0, 0.1);
    CHECK_NEAR (change (*fx, 300.0, 0.7f), -12.0, 0.5);
    CHECK (std::abs (change (*fx, 6000.0, 0.7f)) < 0.5);
}

TEST_CASE ("Efectos: el ecualizador centro/lados toca uno sin el otro")
{
    auto fx = createEffect ("mseq");
    fx->prepare (sr, 512);
    set (*fx, "sideLowCut", 200.0f);
    CHECK (change (*fx, 50.0, 0.5f, -1.0f) < -35.0);         // los lados
    CHECK_NEAR (change (*fx, 50.0, 0.5f), 0.0, 0.01);        // el centro
    set (*fx, "midGain", 6.0f);
    CHECK_NEAR (change (*fx, 1000.0, 0.2f), 6.0, 0.1);
    CHECK_NEAR (change (*fx, 1000.0, 0.2f, -1.0f), 0.0, 0.2);
}

TEST_CASE ("Efectos: el paso bajos del ecualizador baja hasta los graves")
{
    auto fx = createEffect ("peq");
    fx->prepare (sr, 512);
    set (*fx, "lpSlope", 2.0f);
    set (*fx, "lpFreq", 200.0f);
    CHECK_NEAR (fx->getParam (fx->paramIndex ("lpFreq")), 200.0, 0.01);
    CHECK (change (*fx, 2000.0, 0.5f) < -30.0);
    CHECK (std::abs (change (*fx, 50.0, 0.5f)) < 1.0);
}

TEST_CASE ("Medidor de mezcla: cada tono en su octava, anchura y cresta")
{
    MixMeter meter (sr, nullptr);
    const auto l = sine (1000.0, 3.0, 0.5f);
    meter.process (l.data(), l.data(), static_cast<int> (l.size()));
    const auto r = meter.finish();
    CHECK_NEAR (r.octaveDb[5], -9.03, 0.2);         // seno de 0,5: -9 dB de potencia media
    CHECK (r.octaveDb[2] < -60.0);
    CHECK_NEAR (r.crestDb, 3.01, 0.05);
    CHECK_NEAR (r.width, 0.0, 1.0e-6);
    CHECK_NEAR (r.lufs, -6.03, 0.3);

    MixMeter wide (sr, nullptr);
    auto inverted = l;
    for (auto& x : inverted) x = -x;
    wide.process (l.data(), inverted.data(), static_cast<int> (l.size()));
    CHECK_NEAR (wide.finish().width, 1.0, 1.0e-6);
}
