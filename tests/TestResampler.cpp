#include "TestFramework.h"
#include "dsp/Resampler.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using amt::dsp::Resampler;

namespace
{
    std::vector<float> sine (double hz, double rate, int length, float amplitude = 0.5f)
    {
        std::vector<float> v (static_cast<size_t> (length));
        for (int i = 0; i < length; ++i)
            v[static_cast<size_t> (i)] = amplitude * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / rate));
        return v;
    }

    /** Nivel (dBFS de pico) de una frecuencia en la parte central de la señal (DFT de un bin con ventana de Hann). */
    double levelDb (const std::vector<float>& x, double hz, double rate)
    {
        const int a = 4000, b = static_cast<int> (x.size()) - 4000;
        double re = 0.0, im = 0.0;
        for (int i = a; i < b; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * (i - a) / (b - a));
            re += x[static_cast<size_t> (i)] * w * std::cos (2.0 * std::numbers::pi * hz * i / rate);
            im += x[static_cast<size_t> (i)] * w * std::sin (2.0 * std::numbers::pi * hz * i / rate);
        }
        return 20.0 * std::log10 (std::sqrt (re * re + im * im) / ((b - a) * 0.25) + 1.0e-12);
    }
}

TEST_CASE ("Resampler: de 48 a 44,1 kHz quita lo que no cabe en vez de plegarlo")
{
    const Resampler r (48000.0, 44100.0);
    const auto in = sine (23000.0, 48000.0, 48000);
    const auto out = r.process (in.data(), static_cast<std::int64_t> (in.size()));
    CHECK (out.size() == 44100);
    // Sin filtro, el tono de 23 kHz aparecería a 21,1 kHz con su nivel (-6 dBFS)
    CHECK (levelDb (out, 21100.0, 44100.0) < -90.0);
}

TEST_CASE ("Resampler: la banda útil pasa intacta")
{
    const Resampler down (48000.0, 44100.0);
    for (double hz : { 100.0, 1000.0, 10000.0, 19000.0 })
    {
        const auto in = sine (hz, 48000.0, 48000);
        const auto out = down.process (in.data(), static_cast<std::int64_t> (in.size()));
        CHECK (std::abs (levelDb (out, hz, 44100.0) - (-6.02)) < 0.1);
    }
}

TEST_CASE ("Resampler: a la mitad (transcripción) no pliega los agudos")
{
    const Resampler r (44100.0, 22050.0);
    const auto in = sine (15000.0, 44100.0, 44100);
    const auto out = r.process (in.data(), static_cast<std::int64_t> (in.size()));
    CHECK (out.size() == 22050);
    CHECK (levelDb (out, 22050.0 - 15000.0, 22050.0) < -90.0);
    const auto low = sine (5000.0, 44100.0, 44100);
    const auto outLow = r.process (low.data(), static_cast<std::int64_t> (low.size()));
    CHECK (std::abs (levelDb (outLow, 5000.0, 22050.0) - (-6.02)) < 0.1);
}

TEST_CASE ("Resampler: al subir la frecuencia la onda sale limpia y en su sitio")
{
    const Resampler r (44100.0, 48000.0);
    const auto in = sine (1000.0, 44100.0, 44100);
    const auto out = r.process (in.data(), static_cast<std::int64_t> (in.size()));
    CHECK (out.size() == 48000);
    // Comparada con la onda ideal a 48 kHz (sin retardo), lejos de los bordes
    const auto ideal = sine (1000.0, 48000.0, 48000);
    double worst = 0.0;
    for (size_t i = 2000; i < 46000; ++i)
        worst = std::max (worst, static_cast<double> (std::abs (out[i] - ideal[i])));
    CHECK (worst < 1.0e-4);
}

TEST_CASE ("Resampler: misma frecuencia, copia exacta")
{
    const Resampler r (44100.0, 44100.0);
    CHECK (r.isIdentity());
    const std::vector<float> in { 0.1f, -0.2f, 0.3f };
    const auto out = r.process (in.data(), 3);
    CHECK (out == in);
}

TEST_CASE ("Resampler: las dos rutas (polifase y tabla) dan lo mismo")
{
    // 44,1 → 48 kHz va por polifase; con una frecuencia no entera, por la tabla interpolada
    const auto in = sine (3000.0, 44100.0, 44100);
    const Resampler fast (44100.0, 48000.0);
    const Resampler table (44100.0, 48000.000001);
    const auto a = fast.process (in.data(), static_cast<std::int64_t> (in.size()));
    const auto b = table.process (in.data(), static_cast<std::int64_t> (in.size()));
    CHECK (a.size() == b.size());
    double worst = 0.0;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
        worst = std::max (worst, static_cast<double> (std::abs (a[i] - b[i])));
    CHECK (worst < 1.0e-4);
    // Y la de la tabla también quita lo que no cabe al bajar
    const Resampler odd (48000.0, 44099.5);
    const auto high = sine (23000.0, 48000.0, 48000);
    const auto out = odd.process (high.data(), static_cast<std::int64_t> (high.size()));
    CHECK (levelDb (out, 44099.5 - 23000.0, 44099.5) < -90.0);
}

TEST_CASE ("Resampler: los bordes cuentan silencio fuera de la señal")
{
    const Resampler r (48000.0, 44100.0);
    const std::vector<float> one { 1.0f };
    const auto out = r.process (one.data(), 1);
    CHECK (out.size() == 1);
    CHECK (std::abs (out[0] - 44100.0f / 48000.0f * 0.95f) < 0.01f);   // pico del núcleo: la ganancia del filtro estrechado
}

TEST_CASE ("Resampler: por trozos da exactamente lo mismo que de una vez")
{
    std::vector<float> in (60000);
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = static_cast<float> ((i * 2654435761u >> 7) % 2001u) / 1000.0f - 1.0f;
    const double rates[][2] { { 44100.0, 48000.0 }, { 48000.0, 44100.0 }, { 96000.0, 44100.0 }, { 48000.0, 48000.0 }, { 48000.0, 44099.5 } };
    for (const auto& pair : rates)
    {
        const Resampler r (pair[0], pair[1]);
        const auto length = static_cast<std::int64_t> (in.size());
        const auto whole = r.process (in.data(), length);
        const auto total = static_cast<std::int64_t> (whole.size());
        std::vector<float> parts (whole.size());
        for (std::int64_t at = 0; at < total; at += 7001)
        {
            const auto n = std::min<std::int64_t> (7001, total - at);
            const auto needed = r.inputFor (at, n);
            const auto from = std::clamp<std::int64_t> (needed.first, 0, length), to = std::clamp<std::int64_t> (needed.end, from, length);
            // Copia del tamaño justo: leer fuera lo vería el sanitizador
            const std::vector<float> piece (in.begin() + from, in.begin() + to);
            r.processPart (piece.data(), from, to - from, at, parts.data() + at, n);
        }
        CHECK (parts == whole);
    }
}
