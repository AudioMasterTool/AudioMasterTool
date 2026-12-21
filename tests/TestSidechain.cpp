#include "TestFramework.h"
#include "dsp/fx/Sidechain.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace amt::dsp::fx;

namespace
{
    constexpr double sr = 48000.0;
    using Signal = std::vector<float>;

    Signal sine (double hz, double seconds, float amplitude)
    {
        Signal s (static_cast<size_t> (seconds * sr));
        for (size_t i = 0; i < s.size(); ++i)
            s[i] = amplitude * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / sr));
        return s;
    }

    /** Pasa 'audio' por el efecto con esa clave (nullptr = sin clave), en bloques de 'block'. */
    void run (Effect& fx, Signal& audio, const Signal* key, int block = 256)
    {
        for (size_t i = 0; i < audio.size(); i += static_cast<size_t> (block))
        {
            const int n = static_cast<int> (std::min (static_cast<size_t> (block), audio.size() - i));
            if (key != nullptr)
                fx.setKeyInput (key->data() + i, key->data() + i);
            fx.process (audio.data() + i, audio.data() + i, n);
        }
    }

    float peak (const Signal& s, double from, double to)
    {
        float m = 0.0f;
        for (auto i = static_cast<size_t> (from * sr); i < std::min (s.size(), static_cast<size_t> (to * sr)); ++i)
            m = std::max (m, std::abs (s[i]));
        return m;
    }

    double db (double g) { return 20.0 * std::log10 (std::max (g, 1.0e-9)); }

    void set (Effect& fx, const char* id, float v) { fx.setParam (fx.paramIndex (id), v); }
}

TEST_CASE ("Sidechain: el orden de los mandos coincide con el catálogo")
{
    SidechainCompressor fx;
    CHECK (fx.numParams() == SidechainCompressor::numParameters);
    CHECK (fx.paramIndex ("threshold") == SidechainCompressor::threshold);
    CHECK (fx.paramIndex ("hold") == SidechainCompressor::hold);
    CHECK (fx.paramIndex ("range") == SidechainCompressor::range);
    CHECK (fx.paramIndex ("keyLowCut") == SidechainCompressor::keyLowCut);
    CHECK (fx.paramIndex ("keyHighCut") == SidechainCompressor::keyHighCut);
    CHECK (fx.paramIndex ("listen") == SidechainCompressor::listen);
    CHECK (fx.hasKeyInput());
    CHECK (! createEffect ("compressor")->hasKeyInput());
}

TEST_CASE ("Sidechain: curva de reducción con codo suave y tope")
{
    const auto r = [] (float level, float range = 48.0f) { return SidechainCompressor::reductionFor (level, -30.0f, 4.0f, range); };
    CHECK_NEAR (r (-60.0f), 0.0, 1e-6);
    CHECK_NEAR (r (-33.0f), 0.0, 1e-5);              // empieza 3 dB antes del umbral
    CHECK_NEAR (r (-27.0f), 2.25, 1e-4);             // fuera del codo: 3 dB por encima x (1 - 1/4)
    CHECK_NEAR (r (-10.0f), 15.0, 1e-4);
    CHECK_NEAR (r (-10.0f, 6.0f), 6.0, 1e-6);
    float previous = 0.0f;
    for (float level = -40.0f; level < 0.0f; level += 0.1f)
    {
        const float now = r (level);
        CHECK (now >= previous - 1e-5f && now - previous < 0.1f);      // sube sin saltos
        previous = now;
    }
}

TEST_CASE ("Sidechain: baja con la clave y vuelve al callar")
{
    SidechainCompressor fx;
    fx.prepare (sr, 256);
    set (fx, "threshold", -30.0f);
    set (fx, "ratio", 4.0f);
    set (fx, "range", 48.0f);
    auto audio = sine (1000.0, 2.0, 0.5f);
    Signal key (audio.size(), 0.0f);
    const auto kick = sine (60.0, 0.5, 0.3162f);      // -10 dB durante medio segundo
    std::copy (kick.begin(), kick.end(), key.begin() + static_cast<long> (0.5 * sr));
    run (fx, audio, &key);

    CHECK_NEAR (db (peak (audio, 0.1, 0.49) / 0.5), 0.0, 0.05);       // antes: intacta
    CHECK_NEAR (db (peak (audio, 0.8, 0.98) / 0.5), -15.0, 1.0);      // 20 dB por encima x 3/4
    CHECK_NEAR (db (peak (audio, 1.9, 2.0) / 0.5), 0.0, 0.1);         // ha vuelto
    // La ganancia no vibra con la onda del bombo: máximo y mínimo por tramos de 5 ms muy parecidos
    float low = 1.0f, high = 0.0f;
    for (double t = 0.8; t < 0.98; t += 0.005)
    {
        const float p = peak (audio, t, t + 0.005);
        low = std::min (low, p);
        high = std::max (high, p);
    }
    CHECK (db (high / low) < 0.5);
}

TEST_CASE ("Sidechain: con la clave en silencio no toca nada; sin clave se sigue a sí mismo")
{
    SidechainCompressor fx;
    fx.prepare (sr, 256);
    const auto original = sine (1000.0, 0.5, 0.8f);
    const Signal silent (original.size(), 0.0f);
    auto audio = original;
    run (fx, audio, &silent);
    CHECK (audio == original);
    CHECK (fx.currentReductionDb() == 0.0f);

    fx.reset();
    audio = original;
    run (fx, audio, nullptr);
    CHECK (db (peak (audio, 0.3, 0.5) / 0.8) < -6.0);
    CHECK (fx.currentReductionDb() > 6.0f);
}

TEST_CASE ("Sidechain: el filtro de la clave separa el bombo del charles")
{
    const auto reductionWith = [] (double hz, float highCut)
    {
        SidechainCompressor fx;
        fx.prepare (sr, 256);
        set (fx, "keyHighCut", highCut);
        auto audio = sine (440.0, 0.5, 0.5f);
        const auto key = sine (hz, 0.5, 0.3f);
        run (fx, audio, &key);
        return fx.currentReductionDb();
    };
    CHECK (reductionWith (8000.0, 20000.0f) > 10.0f);
    CHECK (reductionWith (8000.0, 150.0f) < 0.01f);
    CHECK (reductionWith (60.0, 150.0f) > 10.0f);
}

TEST_CASE ("Sidechain: el resultado no depende del tamaño de bloque")
{
    const auto render = [] (int block)
    {
        SidechainCompressor fx;
        fx.prepare (sr, 2048);
        auto audio = sine (300.0, 0.5, 0.5f);
        const auto key = sine (55.0, 0.5, 0.5f);
        run (fx, audio, &key, block);
        return audio;
    };
    CHECK (render (2048) == render (37));
}

TEST_CASE ("Sidechain: oír clave deja solo la clave")
{
    SidechainCompressor fx;
    set (fx, "listen", 1.0f);
    fx.prepare (sr, 256);
    auto audio = sine (1000.0, 0.3, 0.5f);
    const auto key = sine (200.0, 0.3, 0.25f);
    run (fx, audio, &key);
    float worst = 0.0f;
    for (size_t i = 0; i < audio.size(); ++i)
        worst = std::max (worst, std::abs (audio[i] - key[i]));
    CHECK (worst < 1.0e-5f);
}
