#include "TestFramework.h"
#include "dsp/AudioEdit.h"

#include <cmath>
#include <numbers>
#include <random>

using namespace amt::dsp::edit;

namespace
{
    Channels ramp (size_t n, int channels = 2)
    {
        Channels a (static_cast<size_t> (channels), std::vector<float> (n));
        for (size_t i = 0; i < n; ++i)
            for (auto& c : a)
                c[i] = static_cast<float> (i);
        return a;
    }

    double rms (const std::vector<float>& x, size_t from, size_t to)
    {
        double e = 0.0;
        for (size_t i = from; i < to; ++i)
            e += static_cast<double> (x[i]) * x[i];
        return std::sqrt (e / static_cast<double> (to - from));
    }
}

TEST_CASE ("Editor de audio: cortar, copiar, pegar, recortar, silencio")
{
    auto a = ramp (100);
    const auto piece = copyRange (a, 10, 20);
    CHECK (length (piece) == 10 && piece[0][0] == 10.0f && piece[1][9] == 19.0f);
    eraseRange (a, 10, 20);
    CHECK (length (a) == 90 && a[0][10] == 20.0f);
    insert (a, 0, piece);
    CHECK (length (a) == 100 && a[0][0] == 10.0f && a[0][10] == 0.0f);
    cropTo (a, 5, 15);
    CHECK (length (a) == 10 && a[0][0] == 15.0f);
    silence (a, 2, 4);
    CHECK (a[0][2] == 0.0f && a[1][3] == 0.0f && a[0][4] != 0.0f);
    insertSilence (a, 1, 3);
    CHECK (length (a) == 13 && a[0][1] == 0.0f && a[0][4] == 16.0f);
    // Fuera de rango: se recorta, no revienta
    eraseRange (a, 10, 1000);
    CHECK (length (a) == 10);
    // Pegar mono en estéreo y estéreo en mono
    auto mono = ramp (4, 1);
    insert (a, 0, mono);
    CHECK (a[1][3] == 3.0f);
    Channels st { { 1.0f, 1.0f }, { 3.0f, 3.0f } };
    insert (mono, 0, st);
    CHECK (mono[0][0] == 2.0f);
}

TEST_CASE ("Editor de audio: fundidos, volumen, normalizar, al revés, continua, canales")
{
    Channels a (2, std::vector<float> (1000, 0.5f));
    fade (a, 0, 100, true, FadeCurve::linear);
    CHECK (a[0][0] == 0.0f && std::abs (a[0][99] - 0.5f) < 1e-6f && std::abs (a[0][50] - 0.5f * 50.0f / 99.0f) < 1e-5f);
    fade (a, 900, 1000, false, FadeCurve::equalPower);
    CHECK (std::abs (a[1][999]) < 1e-6f && std::abs (a[1][900] - 0.5f) < 1e-6f);
    CHECK_NEAR (peakDb (a, 0, 1000), 20.0 * std::log10 (0.5), 1e-6);
    const double g = normalizePeak (a, 0, 1000, -1.0);
    CHECK_NEAR (g, -1.0 - 20.0 * std::log10 (0.5), 1e-6);
    CHECK_NEAR (peakDb (a, 0, 1000), -1.0, 1e-5);
    gain (a, 0, 1000, -6.0);
    CHECK_NEAR (peakDb (a, 0, 1000), -7.0, 1e-5);

    auto r = ramp (10);
    reverse (r, 2, 6);
    CHECK (r[0][2] == 5.0f && r[0][5] == 2.0f && r[0][6] == 6.0f);
    invert (r, 0, 1);
    CHECK (r[0][0] == -0.0f && r[1][0] == -0.0f);

    // Continua de 0,3 con un seno encima: se va la continua, el seno se queda
    const double sr = 48000.0;
    Channels dc (1, std::vector<float> (static_cast<size_t> (sr * 2)));
    for (size_t i = 0; i < dc[0].size(); ++i)
        dc[0][i] = static_cast<float> (0.3 + 0.2 * std::sin (2.0 * std::numbers::pi * 440.0 * static_cast<double> (i) / sr));
    removeDc (dc, sr);
    double mean = 0.0;
    for (size_t i = 24000; i < 72000; ++i)
        mean += dc[0][i];
    mean /= 48000.0;
    std::cout << "    continua tras quitarla: " << mean << ", seno " << rms (dc[0], 24000, 72000) * std::sqrt (2.0) << "\n";
    CHECK (std::abs (mean) < 0.01);
    CHECK_NEAR (rms (dc[0], 24000, 72000) * std::sqrt (2.0), 0.2, 0.005);

    auto s = ramp (5);
    setChannelCount (s, 1);
    CHECK (s.size() == 1 && s[0][4] == 4.0f);
    setChannelCount (s, 2);
    CHECK (s.size() == 2 && s[1][4] == 4.0f);
}

TEST_CASE ("Editor de audio: quitar ruido con un perfil")
{
    const double sr = 44100.0;
    const size_t n = static_cast<size_t> (sr * 6.0);
    std::mt19937 rng (4);
    std::normal_distribution<float> noise (0.0f, 0.02f);
    Channels clean (1, std::vector<float> (n, 0.0f)), noisy (1, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
    {
        // 1 s de solo ruido y después una nota con armónicos
        if (i >= static_cast<size_t> (sr))
        {
            const double t = static_cast<double> (i) / sr;
            for (int h = 1; h <= 4; ++h)
                clean[0][i] += static_cast<float> (0.2 / h * std::sin (2.0 * std::numbers::pi * 330.0 * h * t));
        }
        noisy[0][i] = clean[0][i] + noise (rng);
    }
    const auto profile = learnNoise (noisy, 0, static_cast<size_t> (sr * 0.9));
    CHECK (profile.isValid());
    auto out = noisy;
    DenoiseSettings s;
    s.reductionDb = 24.0;
    CHECK (denoise (out, 0, n, profile, s));

    auto errorDb = [&] (const Channels& x, size_t from, size_t to)
    {
        double e = 0.0, p = 0.0;
        for (size_t i = from; i < to; ++i)
        {
            e += (x[0][i] - clean[0][i]) * (x[0][i] - clean[0][i]);
            p += clean[0][i] * clean[0][i];
        }
        return 10.0 * std::log10 (p / e);
    };
    const size_t a = static_cast<size_t> (sr * 2), b = static_cast<size_t> (sr * 5);
    const double before = errorDb (noisy, a, b), after = errorDb (out, a, b);
    const double silentBefore = rms (noisy[0], 2000, 40000), silentAfter = rms (out[0], 2000, 40000);
    std::cout << "    relación señal/ruido " << before << " -> " << after << " dB; ruido solo " << 20.0 * std::log10 (silentBefore)
              << " -> " << 20.0 * std::log10 (silentAfter) << " dBFS; nivel de la nota " << rms (clean[0], a, b) << " -> " << rms (out[0], a, b) << "\n";
    CHECK (after > before + 8.0);
    CHECK (20.0 * std::log10 (silentBefore / silentAfter) > 15.0);
    CHECK (std::abs (20.0 * std::log10 (rms (out[0], a, b) / rms (clean[0], a, b))) < 0.5);

    // Solo un tramo: lo de fuera no cambia
    auto part = noisy;
    CHECK (denoise (part, static_cast<size_t> (sr * 3), static_cast<size_t> (sr * 4), profile, s));
    CHECK (part[0][static_cast<size_t> (sr * 2)] == noisy[0][static_cast<size_t> (sr * 2)]);
    CHECK (part[0][static_cast<size_t> (sr * 5)] == noisy[0][static_cast<size_t> (sr * 5)]);
    CHECK (! learnNoise (noisy, 0, 100).isValid());
}

TEST_CASE ("Editor de audio: silencios, sonoridad y lotes")
{
    const double sr = 48000.0;
    Channels a (2, std::vector<float> (48000, 0.0f));
    for (size_t i = 10000; i < 20000; ++i)
        a[0][i] = a[1][i] = 0.5f;
    trimSilence (a, -60.0, 100);
    CHECK (length (a) == 10200 && a[0][99] == 0.0f && a[0][100] == 0.5f);

    // Seno de 1 kHz a -20 dBFS (unos -23 LUFS): normalizar a -16 LUFS sin pasar de -1 dBTP
    const size_t n = static_cast<size_t> (sr * 8);
    Channels s (2, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
        s[0][i] = s[1][i] = static_cast<float> (0.1 * std::sin (2.0 * std::numbers::pi * 1000.0 * static_cast<double> (i) / sr));
    const auto original = s;
    double lufs = 0.0, tp = 0.0;
    measureLoudness (s, 0, n, sr, lufs, tp);
    CHECK (normalizeLoudness (s, 0, n, sr, -16.0, -1.0));
    double outLufs = 0.0, outTp = 0.0;
    measureLoudness (s, 0, n, sr, outLufs, outTp);
    std::cout << "    " << lufs << " LUFS -> " << outLufs << " LUFS, pico " << outTp << " dBTP\n";
    CHECK_NEAR (outLufs, -16.0, 0.3);
    CHECK (outTp <= -0.9);
    // Neutra: es la misma onda con más volumen (sin limitar, porque el pico queda lejos del techo)
    const double ratio = s[0][n / 2 + 12] / original[0][n / 2 + 12];
    double maxDiff = 0.0;
    for (size_t i = n / 4; i < 3 * n / 4; ++i)
        maxDiff = std::max (maxDiff, std::abs (s[0][i] - ratio * original[0][i]));
    CHECK (maxDiff < 1e-3);

    // Lote: mono, continua, normalizar a pico y fundidos
    Channels b (2, std::vector<float> (n));
    for (size_t i = 0; i < n; ++i)
    {
        b[0][i] = static_cast<float> (0.2 + 0.1 * std::sin (2.0 * std::numbers::pi * 200.0 * static_cast<double> (i) / sr));
        b[1][i] = b[0][i];
    }
    BatchSettings bs;
    bs.channels = 1;
    bs.removeDc = true;
    bs.normalize = BatchSettings::Normalize::peak;
    bs.peakDb = -3.0;
    bs.fadeInMs = 100.0;
    bs.fadeOutMs = 100.0;
    CHECK (processBatch (b, sr, bs));
    CHECK (b.size() == 1);
    // Los fundidos van después: el pico queda en -3 o justo por debajo si estaba en un extremo
    CHECK (peakDb (b, 0, length (b)) <= -3.0 + 1e-4);
    CHECK_NEAR (peakDb (b, length (b) / 4, 3 * length (b) / 4), -3.0, 0.3);
    CHECK (b[0][0] == 0.0f && std::abs (b[0][length (b) - 1]) < 1e-6f);
    CHECK (! processBatch (b, sr, bs, [] (double) { return false; }));
}
