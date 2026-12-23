#include "TestFramework.h"
#include "dsp/Mastering.h"

#include <chrono>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace amt::dsp;
using namespace amt::dsp::mastering;

namespace
{
    constexpr double sr = 44100.0;
    using Buffers = std::vector<std::vector<float>>;

    /** "Música" de prueba: acordes con armónicos, bajo, bombo y ruido de platos, con partes suaves y fuertes. */
    Buffers song (double seconds, double levelDb, unsigned seed = 1)
    {
        const auto n = static_cast<size_t> (seconds * sr);
        Buffers b (2, std::vector<float> (n, 0.0f));
        std::mt19937 rng (seed);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        const double chords[4][3] = { { 261.6, 329.6, 392.0 }, { 196.0, 246.9, 293.7 }, { 220.0, 261.6, 329.6 }, { 174.6, 220.0, 261.6 } };
        for (size_t i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const int bar = static_cast<int> (t / 2.0) % 4;
            const double section = (static_cast<int> (t / 8.0) % 2 == 0) ? 0.4 : 1.0;    // estrofa suave, estribillo fuerte
            const double beatPhase = std::fmod (t, 0.5);
            double l = 0.0, r = 0.0;
            for (int k = 0; k < 3; ++k)
                for (int h = 1; h <= 5; ++h)
                {
                    const double v = std::sin (2.0 * std::numbers::pi * chords[bar][k] * h * t) / h * 0.08;
                    l += v * (k == 0 ? 1.2 : 0.8);
                    r += v * (k == 2 ? 1.2 : 0.8);
                }
            const double bass = 0.25 * std::sin (2.0 * std::numbers::pi * chords[bar][0] / 4.0 * t);
            const double kick = 0.6 * std::exp (-beatPhase * 25.0) * std::sin (2.0 * std::numbers::pi * 55.0 * beatPhase);
            const double hat = 0.03 * std::exp (-std::fmod (t, 0.25) * 60.0) * noise (rng);
            l = section * (l + bass + kick) + hat;
            r = section * (r + bass + kick) + 0.8 * hat;
            b[0][i] = static_cast<float> (l);
            b[1][i] = static_cast<float> (r);
        }
        double lufs, tp, range;
        const float* ch[2] = { b[0].data(), b[1].data() };
        measure (ch, 2, n, sr, lufs, tp, range);
        const auto g = static_cast<float> (std::pow (10.0, (levelDb - lufs) / 20.0));
        for (auto& c : b)
            for (auto& v : c)
                v *= g;
        return b;
    }

    bool run (const Buffers& in, const Settings& s, Buffers& out, Report& r, const std::vector<double>* curve = nullptr)
    {
        std::vector<const float*> ch;
        for (const auto& c : in)
            ch.push_back (c.data());
        return process (ch.data(), static_cast<int> (ch.size()), in[0].size(), sr, s, curve, out, &r);
    }

    Spectrum spectrumOf (const Buffers& b)
    {
        std::vector<const float*> ch;
        for (const auto& c : b)
            ch.push_back (c.data());
        return averageSpectrum (ch.data(), static_cast<int> (ch.size()), b[0].size(), sr);
    }

    Settings neutral()
    {
        Settings s;
        s.highPassHz = 0.0;
        s.normalize = false;
        s.ceilingDbTp = 0.0;
        return s;
    }
}

TEST_CASE ("Máster: llega a la sonoridad pedida sin pasar el techo de pico real (todos los estilos)")
{
    const auto in = song (32.0, -24.0);
    for (const auto& preset : presets())
    {
        Buffers out;
        Report r;
        const auto start = std::chrono::steady_clock::now();
        CHECK (run (in, preset.settings, out, r));
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        std::cout << "    " << preset.name << ": " << r.inLufs << " -> " << r.outLufs << " LUFS (objetivo " << preset.settings.targetLufs
                  << "), pico real " << r.outTruePeak << " dBTP, LRA " << r.inRange << " -> " << r.outRange
                  << ", limitador máx " << r.limiterMaxDb << " / media " << r.limiterAverageDb << " dB, pegamento " << r.glueMaxDb
                  << " dB (" << ms << " ms)\n";
        CHECK (out.size() == 2 && out[0].size() == in[0].size());
        CHECK_NEAR (r.outLufs, preset.settings.targetLufs, 0.3);
        CHECK (r.outTruePeak <= preset.settings.ceilingDbTp + 0.05);
        bool finite = true;
        for (const auto& c : out)
            for (float v : c)
                finite = finite && std::isfinite (v);
        CHECK (finite);
    }
}

TEST_CASE ("Máster: con todo apagado y por debajo del techo, la salida es la entrada")
{
    const auto in = song (6.0, -30.0);
    Buffers out;
    Report r;
    CHECK (run (in, neutral(), out, r));
    float diff = 0.0f;
    for (size_t c = 0; c < 2; ++c)
        for (size_t i = 0; i < in[c].size(); ++i)
            diff = std::max (diff, std::abs (out[c][i] - in[c][i]));
    std::cout << "    diferencia máxima " << diff << "\n";
    CHECK (diff < 1e-6f);
    CHECK_NEAR (r.limiterMaxDb, 0.0, 1e-9);
}

TEST_CASE ("Máster: el limitador ve los picos entre muestras")
{
    // Seno a fs/4 desfasado 45°: las muestras valen ±0,707 pero el pico real es 1 (0 dBTP)
    const size_t n = static_cast<size_t> (sr * 5.0);
    Buffers in (2, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
        in[0][i] = in[1][i] = static_cast<float> (std::sin (std::numbers::pi / 2.0 * static_cast<double> (i) + std::numbers::pi / 4.0));
    auto s = neutral();
    s.ceilingDbTp = -1.0;
    Buffers out;
    Report r;
    CHECK (run (in, s, out, r));
    std::cout << "    entrada " << r.inTruePeak << " dBTP -> " << r.outTruePeak << " dBTP (reducción " << r.limiterMaxDb << " dB)\n";
    CHECK (r.inTruePeak > -0.2);
    CHECK (r.outTruePeak <= -0.95);
    CHECK (r.limiterMaxDb > 0.8);
}

TEST_CASE ("Máster: paso alto, tono, graves en mono y anchura")
{
    // 20 Hz con el filtro a 30 Hz (4.º orden): al menos 10 dB menos
    const size_t n = static_cast<size_t> (sr * 4.0);
    Buffers sub (2, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
        sub[0][i] = sub[1][i] = static_cast<float> (0.3 * std::sin (2.0 * std::numbers::pi * 20.0 * static_cast<double> (i) / sr));
    auto s = neutral();
    s.highPassHz = 30.0;
    Buffers out;
    Report r;
    CHECK (run (sub, s, out, r));
    double e0 = 0.0, e1 = 0.0;
    for (size_t i = n / 2; i < n; ++i)
    {
        e0 += sub[0][i] * sub[0][i];
        e1 += out[0][i] * out[0][i];
    }
    const double atten = 10.0 * std::log10 (e0 / e1);
    std::cout << "    20 Hz atenuados " << atten << " dB\n";
    CHECK (atten > 10.0);

    // Aire +4 dB: la banda de 16 kHz sube unos 4 dB y la de 1 kHz casi nada
    std::mt19937 rng (3);
    std::normal_distribution<float> g (0.0f, 0.05f);
    Buffers noise (2, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
        noise[0][i] = noise[1][i] = g (rng);
    s = neutral();
    s.airDb = 4.0;
    CHECK (run (noise, s, out, r));
    const auto before = spectrumOf (noise), after = spectrumOf (out);
    const double air = after[29] - before[29], mid = after[17] - before[17];
    std::cout << "    aire +4: 16 kHz " << air << " dB, 1 kHz " << mid << " dB\n";
    CHECK (air > 3.0 && air < 4.5);
    CHECK (std::abs (mid) < 0.3);

    // Lados con 60 Hz y 1 kHz: graves en mono a 120 Hz quita los 60 Hz de los lados y deja el kHz
    Buffers wide (2, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
    {
        const double t = static_cast<double> (i) / sr;
        const double side = 0.2 * std::sin (2.0 * std::numbers::pi * 60.0 * t) + 0.2 * std::sin (2.0 * std::numbers::pi * 1000.0 * t);
        wide[0][i] = static_cast<float> (side);
        wide[1][i] = static_cast<float> (-side);
    }
    s = neutral();
    s.monoBassHz = 120.0;
    CHECK (run (wide, s, out, r));
    // averageSpectrum mezcla a mono: los lados se cancelan, así que se mide L-R
    Buffers sideIn (1, std::vector<float> (n)), sideOut (1, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
    {
        sideIn[0][i] = wide[0][i] - wide[1][i];
        sideOut[0][i] = out[0][i] - out[1][i];
    }
    const auto si = spectrumOf (sideIn), so = spectrumOf (sideOut);
    std::cout << "    lados: 63 Hz " << so[5] - si[5] << " dB, 1 kHz " << so[17] - si[17] << " dB\n";
    CHECK (so[5] - si[5] < -15.0);
    CHECK (std::abs (so[17] - si[17]) < 0.5);

    s = neutral();
    s.width = 0.0;
    CHECK (run (wide, s, out, r));
    float maxDiff = 0.0f;
    for (size_t i = 0; i < n; ++i)
        maxDiff = std::max (maxDiff, std::abs (out[0][i] - out[1][i]));
    CHECK (maxDiff < 1e-6f);
}

TEST_CASE ("Máster: igualar a una referencia acerca el espectro")
{
    // Fuente apagada (paso bajo) y referencia brillante (ruido blanco)
    const size_t n = static_cast<size_t> (sr * 6.0);
    std::mt19937 rng (8);
    std::normal_distribution<float> g (0.0f, 0.05f);
    Buffers bright (2, std::vector<float> (n)), dull (2, std::vector<float> (n));
    float lp = 0.0f;
    for (size_t i = 0; i < n; ++i)
    {
        const float x = g (rng);
        bright[0][i] = bright[1][i] = x;
        lp += 0.15f * (x - lp);
        dull[0][i] = dull[1][i] = lp * 3.0f;
    }
    const auto ref = spectrumOf (bright), src = spectrumOf (dull);
    const auto curve = matchCurve (src, ref);
    CHECK (curve.size() == static_cast<size_t> (numBands));
    CHECK (curve[26] > 3.0);       // 8 kHz: hay que subir
    for (double c : curve)
        CHECK (std::abs (c) <= 6.0 + 1e-9);

    auto s = neutral();
    s.matchAmount = 1.0;
    Buffers out;
    Report r;
    CHECK (run (dull, s, out, r, &curve));
    const auto res = spectrumOf (out);
    // Distancia de la forma (sin el nivel) a la referencia, antes y después
    auto distance = [&] (const Spectrum& a)
    {
        double mean = 0.0;
        int count = 0;
        for (int b = 8; b < 28; ++b) { mean += ref[static_cast<size_t> (b)] - a[static_cast<size_t> (b)]; ++count; }
        mean /= count;
        double d = 0.0;
        for (int b = 8; b < 28; ++b) d += std::abs (ref[static_cast<size_t> (b)] - a[static_cast<size_t> (b)] - mean);
        return d / count;
    };
    std::cout << "    distancia a la referencia: " << distance (src) << " -> " << distance (res) << " dB\n";
    CHECK (distance (res) < 0.5 * distance (src));
}

TEST_CASE ("Máster: la dinámica comprime lo que sobresale y la calidez no cambia el nivel a lo loco")
{
    const auto in = song (32.0, -18.0, 4);
    auto s = neutral();
    s.multiband = 1.0;
    s.glue = 1.0;
    Buffers out;
    Report r;
    CHECK (run (in, s, out, r));
    std::cout << "    LRA " << r.inRange << " -> " << r.outRange << " LU, pegamento máx " << r.glueMaxDb << " dB\n";
    CHECK (r.glueMaxDb > 1.0);
    CHECK (r.outRange < r.inRange);

    s = neutral();
    s.warmth = 1.0;
    CHECK (run (in, s, out, r));
    std::cout << "    calidez: " << r.inLufs << " -> " << r.outLufs << " LUFS\n";
    CHECK (std::abs (r.outLufs - r.inLufs) < 3.0);
    bool changed = false;
    for (size_t i = 0; i < out[0].size() && ! changed; i += 101)
        changed = std::abs (out[0][i] - in[0][i]) > 1e-4f;
    CHECK (changed);
}

TEST_CASE ("Máster: tramado, cancelación y entradas raras")
{
    std::vector<std::vector<float>> a (1, std::vector<float> (48000, 0.0f));
    addDither (a, 16, 7);
    double sum = 0.0, maxAbs = 0.0;
    for (float v : a[0]) { sum += v; maxAbs = std::max (maxAbs, static_cast<double> (std::abs (v))); }
    CHECK (maxAbs <= 1.0 / 32768.0 + 1e-9);
    CHECK (maxAbs > 0.5 / 32768.0);
    CHECK (std::abs (sum / 48000.0) < 1e-6);

    const auto in = song (6.0, -20.0);
    const float* ch[2] = { in[0].data(), in[1].data() };
    Buffers out;
    int calls = 0;
    CHECK (! process (ch, 2, in[0].size(), sr, presets()[1].settings, nullptr, out, nullptr, [&calls] (double) { return ++calls < 4; }));
    CHECK (out.empty());

    // Mono: sale mono y a la sonoridad pedida
    Report r;
    CHECK (process (ch, 1, in[0].size(), sr, presets()[0].settings, nullptr, out, &r));
    CHECK (out.size() == 1);
    CHECK_NEAR (r.outLufs, -14.0, 0.3);

    // Silencio: no revienta ni sube el ruido
    std::vector<float> silence (44100, 0.0f);
    const float* sc[1] = { silence.data() };
    CHECK (process (sc, 1, silence.size(), sr, presets()[1].settings, nullptr, out, &r));
    float peak = 0.0f;
    for (float v : out[0]) peak = std::max (peak, std::abs (v));
    CHECK (peak == 0.0f);
}

TEST_CASE ("Máster avanzado: con los parámetros del modo sencillo da lo mismo")
{
    const auto in = song (12.0, -20.0, 6);
    Buffers simple, advanced;
    Report r1, r2;
    CHECK (run (in, presets()[1].settings, simple, r1));
    CHECK (! std::isnan (r1.effective.bands[0].thresholdDb) && ! std::isnan (r1.effective.glue.thresholdDb));
    auto s = presets()[1].settings;
    s.advanced = r1.effective;
    s.advanced.enabled = true;
    CHECK (run (in, s, advanced, r2));
    float diff = 0.0f;
    for (size_t c = 0; c < 2; ++c)
        for (size_t i = 0; i < in[c].size(); ++i)
            diff = std::max (diff, std::abs (simple[c][i] - advanced[c][i]));
    std::cout << "    diferencia entre sencillo y avanzado equivalente: " << diff << "\n";
    CHECK (diff < 1e-5f);
}

TEST_CASE ("Máster avanzado: compresor de bus con umbral, ratio y detección filtrada")
{
    const size_t n = static_cast<size_t> (sr * 3.0);
    Buffers tone (2, std::vector<float> (n)), bass (2, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
    {
        const double t = static_cast<double> (i) / sr;
        tone[0][i] = tone[1][i] = static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * 1000.0 * t));
        bass[0][i] = bass[1][i] = static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * 50.0 * t));
    }
    auto s = neutral();
    s.advanced = advancedFromSimple (s);
    s.advanced.enabled = true;
    s.advanced.glue = { true, -20.0, 4.0, 5.0, 100.0, 0.0, 0.0, 0.9, 3.0 };
    Buffers out;
    Report r;
    CHECK (run (tone, s, out, r));
    // Seno de amplitud 0,5: nivel RMS -9,03 dB, 10,97 dB por encima; con 4:1 se quitan 8,2 dB
    std::cout << "    reducción del bus: " << r.glueMaxDb << " dB (esperado 8,2)\n";
    CHECK_NEAR (r.glueMaxDb, 8.23, 0.5);

    // Con el filtro de la detección a 150 Hz, un bajo de 50 Hz casi no lo hace actuar
    CHECK (run (bass, s, out, r));
    const double full = r.glueMaxDb;
    s.advanced.glueSidechainHz = 150.0;
    CHECK (run (bass, s, out, r));
    std::cout << "    bajo de 50 Hz: " << full << " dB sin filtro, " << r.glueMaxDb << " dB con el filtro a 150 Hz\n";
    CHECK (r.glueMaxDb < full - 4.0);
}

TEST_CASE ("Máster avanzado: ganancia y anchura por banda")
{
    const size_t n = static_cast<size_t> (sr * 4.0);
    std::mt19937 rng (12);
    std::normal_distribution<float> g (0.0f, 0.03f);
    Buffers noise (2, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
    {
        noise[0][i] = g (rng);
        noise[1][i] = g (rng);    // descorrelado: todo tiene lados
    }
    auto s = neutral();
    s.advanced = advancedFromSimple (s);
    s.advanced.enabled = true;
    s.advanced.bands[2].makeupDb = 6.0;     // agudos +6 dB (sin comprimir)
    s.advanced.bandWidth[0] = 0.0;          // graves en mono
    Buffers out;
    Report r;
    CHECK (run (noise, s, out, r));
    const auto before = spectrumOf (noise), after = spectrumOf (out);
    std::cout << "    8 kHz " << after[26] - before[26] << " dB, 1 kHz " << after[17] - before[17] << " dB\n";
    CHECK_NEAR (after[26] - before[26], 6.0, 0.6);
    CHECK (std::abs (after[17] - before[17]) < 0.6);
    Buffers sideIn (1, std::vector<float> (n)), sideOut (1, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
    {
        sideIn[0][i] = noise[0][i] - noise[1][i];
        sideOut[0][i] = out[0][i] - out[1][i];
    }
    const auto si = spectrumOf (sideIn), so = spectrumOf (sideOut);
    std::cout << "    lados: 50 Hz " << so[4] - si[4] << " dB, 1 kHz " << so[17] - si[17] << " dB\n";
    CHECK (so[4] - si[4] < -15.0);
    CHECK (std::abs (so[17] - si[17]) < 0.6);
}

TEST_CASE ("Máster: el recorte ahorra trabajo al limitador y el tope de reducción para y avisa")
{
    auto in = song (16.0, -18.0);
    // Golpes muy por encima del resto, como una batería sin tratar
    for (size_t i = 0; i < in[0].size(); i += static_cast<size_t> (sr / 2.0))
        for (size_t k = 0; k < 300 && i + k < in[0].size(); ++k)
            for (auto& ch : in)
                ch[i + k] += 0.7f * std::exp (-static_cast<float> (k) / 60.0f) * std::sin (0.12f * static_cast<float> (k));
    const float* channels[2] = { in[0].data(), in[1].data() };
    Settings s;
    s.highPassHz = 0.0;
    s.targetLufs = -11.0;
    s.ceilingDbTp = -1.0;
    Buffers out;
    Report plain, clipped, capped;
    CHECK (process (channels, 2, in[0].size(), sr, s, nullptr, out, &plain));
    s.clipDb = 6.0;
    CHECK (process (channels, 2, in[0].size(), sr, s, nullptr, out, &clipped));
    CHECK (clipped.outTruePeak <= -0.95);
    CHECK_NEAR (clipped.outLufs, -11.0, 0.5);
    CHECK (clipped.limiterMaxDb < plain.limiterMaxDb - 3.0);
    CHECK (clipped.clipMaxDb > 2.0 && clipped.clipMaxDb <= 6.1);
    s.clipDb = 0.0;
    s.maxReductionDb = 3.0;
    CHECK (process (channels, 2, in[0].size(), sr, s, nullptr, out, &capped));
    CHECK (capped.limiterMaxDb <= 3.3);
    CHECK (capped.reductionCapped);
    CHECK (capped.outLufs < -11.5);
    CHECK (! capped.warnings.empty());
}
