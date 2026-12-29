#include "TestFramework.h"
#include "dsp/fx/Effect.h"
#include "dsp/fx/Filters.h"
#include "dsp/fx/Presets.h"
#include "dsp/PitchCorrector.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <set>
#include <vector>

using namespace amt::dsp::fx;

namespace
{
    constexpr double sr = 48000.0;

    std::vector<float> sine (float freq, float amplitude, int n)
    {
        std::vector<float> v (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
            v[static_cast<size_t> (i)] = amplitude * std::sin (2.0f * std::numbers::pi_v<float> * freq * static_cast<float> (i) / static_cast<float> (sr));
        return v;
    }

    float rms (const std::vector<float>& v, size_t from = 0)
    {
        double s = 0.0;
        for (size_t i = from; i < v.size(); ++i) s += static_cast<double> (v[i]) * v[i];
        return static_cast<float> (std::sqrt (s / static_cast<double> (std::max<size_t> (1, v.size() - from))));
    }

    bool allFinite (const std::vector<float>& v)
    {
        return std::all_of (v.begin(), v.end(), [] (float x) { return std::isfinite (x) && std::abs (x) < 200.0f; });
    }

    void run (Effect& fx, std::vector<float>& l, std::vector<float>& r, int block = 256)
    {
        for (size_t pos = 0; pos < l.size(); pos += static_cast<size_t> (block))
        {
            const int n = static_cast<int> (std::min (static_cast<size_t> (block), l.size() - pos));
            fx.process (l.data() + pos, r.data() + pos, n);
        }
    }
}

TEST_CASE ("Efectos: catalogo completo y parametros validos")
{
    std::set<std::string> ids;
    for (const auto& d : effectCatalog())
    {
        CHECK (ids.insert (d.id).second);
        CHECK (findEffect (d.id) == &d);
        for (const auto& p : d.params)
        {
            CHECK (p.min < p.max);
            CHECK (p.defaultValue >= p.min && p.defaultValue <= p.max);
        }
        auto fx = createEffect (d.type);
        CHECK (fx != nullptr);
        CHECK (&fx->descriptor() == &d);
    }
    CHECK (effectCatalog().size() == 30);
    CHECK (createEffect ("noexiste") == nullptr);

    auto fx = createEffect (EffectType::delay);
    fx->setParam (0, 99999.0f);
    CHECK_NEAR (fx->getParam (0), 2000.0, 1e-3);
    fx->setParam (4, 0.7f);                       // interruptor
    CHECK_NEAR (fx->getParam (4), 1.0, 1e-6);
    fx->setParam (1, std::nanf (""));             // se ignora
    CHECK (std::isfinite (fx->getParam (1)));
    CHECK (fx->paramIndex ("mix") == 3);
    CHECK (fx->paramIndex ("x") == -1);
}

TEST_CASE ("Efectos: todos estables con ruido, silencio y mono")
{
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> dist (-1.0f, 1.0f);

    for (const auto& d : effectCatalog())
    {
        auto fx = createEffect (d.type);
        fx->prepare (sr, 512);

        // Parámetros extremos
        for (int i = 0; i < fx->numParams(); ++i)
            fx->setParam (i, d.params[static_cast<size_t> (i)].max);

        std::vector<float> l (24000), r (24000);
        for (auto& x : l) x = dist (rng);
        for (auto& x : r) x = dist (rng);
        run (*fx, l, r, 333);
        // Todas las bandas y la salida del EQ paramétrico a +18 dB suman casi +80 dB en los agudos:
        // ahí la señal es enorme a propósito, pero tiene que seguir siendo estable (finita y acotada).
        // (y el de centro/lados, con sus campanas, el nivel de los lados y la salida a tope, casi +60).
        const float limit = d.type == EffectType::parametricEq || d.type == EffectType::midSideEq ? 1.0e5f : 200.0f;
        const auto bounded = [limit] (const std::vector<float>& v)
        {
            return std::all_of (v.begin(), v.end(), [limit] (float x) { return std::isfinite (x) && std::abs (x) < limit; });
        };
        CHECK (bounded (l));
        CHECK (bounded (r));

        // Mono (mismo búfer para los dos canales)
        std::vector<float> m (4800);
        for (auto& x : m) x = dist (rng) * 0.5f;
        fx->process (m.data(), m.data(), static_cast<int> (m.size()));
        CHECK (bounded (m));

        // Tras reset y silencio prolongado, la salida decae
        fx->reset();
        std::vector<float> sl (96000, 0.0f), sr2 (96000, 0.0f);
        run (*fx, sl, sr2);
        CHECK (rms (sl, 90000) < 1.0e-3f);
    }
}

TEST_CASE ("Efectos: la puerta corta lo que queda bajo el umbral")
{
    auto gate = createEffect (EffectType::gate);
    gate->prepare (sr, 512);
    gate->setParam (0, -40.0f);

    auto quiet = sine (220.0f, 0.003f, 24000);    // ≈ -50 dB
    auto quietR = quiet;
    run (*gate, quiet, quietR);
    CHECK (rms (quiet, 12000) < 0.0005f);

    gate->reset();
    auto loud = sine (220.0f, 0.3f, 24000);
    auto loudR = loud;
    run (*gate, loud, loudR);
    CHECK (rms (loud, 12000) > 0.2f);
}

TEST_CASE ("Efectos: el compresor reduce los picos fuertes")
{
    auto comp = createEffect (EffectType::compressor);
    comp->prepare (sr, 512);
    comp->setParam (0, -30.0f);   // umbral
    comp->setParam (1, 10.0f);    // ratio
    comp->setParam (4, 0.0f);     // sin ganancia de compensación

    auto s = sine (440.0f, 0.9f, 48000);
    auto r = s;
    const float before = rms (s);
    run (*comp, s, r);
    CHECK (rms (s, 24000) < before * 0.25f);
}

TEST_CASE ("Efectos: la distorsion genera armonicos y limita")
{
    for (const auto type : { EffectType::overdrive, EffectType::distortion, EffectType::fuzz, EffectType::amp })
    {
        auto fx = createEffect (type);
        fx->prepare (sr, 512);
        fx->setParam (fx->numParams() - (type == EffectType::amp ? 2 : 1), 0.0f);   // nivel/master a 0 dB

        auto s = sine (200.0f, 0.5f, 48000);
        auto r = s;
        run (*fx, s, r);

        // Energía del 3.er armónico (600 Hz) frente a la fundamental (correlación con senos)
        auto energy = [&] (float f)
        {
            double re = 0.0, im = 0.0;
            for (size_t i = 24000; i < s.size(); ++i)
            {
                const double ph = 2.0 * std::numbers::pi * f * static_cast<double> (i) / sr;
                re += s[i] * std::cos (ph);
                im += s[i] * std::sin (ph);
            }
            return std::sqrt (re * re + im * im);
        };
        CHECK (energy (600.0f) > energy (200.0f) * 0.02);
        CHECK (allFinite (s));
    }
}

TEST_CASE ("Efectos: el delay repite tras el tiempo indicado")
{
    auto delay = createEffect (EffectType::delay);
    delay->prepare (sr, 512);
    delay->setParam (0, 250.0f);   // ms
    delay->setParam (1, 0.0f);     // sin realimentación
    delay->setParam (3, 1.0f);     // mezcla

    // Esperar a que el tiempo suavizado se asiente
    std::vector<float> warm (48000, 0.0f), warmR (48000, 0.0f);
    run (*delay, warm, warmR);

    std::vector<float> l (48000, 0.0f), r (48000, 0.0f);
    l[0] = r[0] = 1.0f;
    run (*delay, l, r);

    const auto peak = static_cast<size_t> (std::max_element (l.begin() + 10, l.end(),
                                                             [] (float a, float b) { return std::abs (a) < std::abs (b); }) - l.begin());
    CHECK (std::abs (static_cast<double> (peak) - 0.25 * sr) <= 2.0);
}

TEST_CASE ("Efectos: tremolo y reverb")
{
    auto trem = createEffect (EffectType::tremolo);
    trem->prepare (sr, 512);
    trem->setParam (0, 4.0f);
    trem->setParam (1, 1.0f);
    std::vector<float> l (48000, 0.5f), r (48000, 0.5f);
    run (*trem, l, r);
    CHECK (*std::min_element (l.begin(), l.end()) < 0.05f);
    CHECK (*std::max_element (l.begin(), l.end()) > 0.45f);

    auto rev = createEffect (EffectType::reverb);
    rev->prepare (sr, 512);
    rev->setParam (3, 1.0f);
    std::vector<float> a (48000, 0.0f), b (48000, 0.0f);
    a[0] = b[0] = 1.0f;
    run (*rev, a, b);
    CHECK (rms (a, 4800) > 1.0e-4f);       // cola de reverb
}

TEST_CASE ("Efectos: presets de fabrica validos")
{
    CHECK (factoryPresets().size() >= 10);
    for (const auto& p : factoryPresets())
    {
        CHECK (! p.name.empty());
        CHECK (! p.pedals.empty());
        for (const auto& pedal : p.pedals)
        {
            auto fx = createEffect (pedal.effectId);
            CHECK (fx != nullptr);
            if (fx)
                for (const auto& [id, value] : pedal.values)
                {
                    const int index = fx->paramIndex (id);
                    CHECK (index >= 0);
                    if (index >= 0)
                    {
                        const auto& info = fx->descriptor().params[static_cast<size_t> (index)];
                        CHECK (value >= info.min && value <= info.max);   // dentro del recorrido del mando
                    }
                }
        }
    }
    // Voz: cada preset con apartado y descripción, y nombres sin repetir
    std::vector<std::string> names;
    int voice = 0;
    for (const auto& p : factoryPresets())
    {
        CHECK (std::find (names.begin(), names.end(), p.name) == names.end());
        names.push_back (p.name);
        if (p.category == "Voz")
        {
            ++voice;
            CHECK (! p.group.empty() && ! p.description.empty());
        }
    }
    CHECK (voice >= 30);
}

TEST_CASE ("Efectos especiales: modulador en anillo y lo-fi")
{
    // Modulador: un La de 1 kHz por 60 Hz da 940 y 1060 Hz y nada de 1 kHz
    auto ring = createEffect ("ringmod");
    CHECK (ring != nullptr);
    ring->setParam (ring->paramIndex ("frequency"), 60.0f);
    ring->prepare (sr, 512);
    std::vector<float> a (48000), b;
    for (size_t i = 0; i < a.size(); ++i)
        a[i] = 0.5f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * static_cast<double> (i) / sr));
    const auto original = a;
    b = a;
    run (*ring, a, b);
    auto level = [] (const std::vector<float>& x, double f)
    {
        const double w = 2.0 * std::numbers::pi * f / sr;
        double s1 = 0.0, s2 = 0.0;
        for (size_t i = 4800; i < x.size(); ++i)
        {
            const double s0 = x[i] + 2.0 * std::cos (w) * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        return std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - 2.0 * std::cos (w) * s1 * s2)) / static_cast<double> (x.size() - 4800) * 2.0;
    };
    std::cout << "    anillo: 1000 Hz " << level (a, 1000.0) << ", 940 Hz " << level (a, 940.0) << ", 1060 Hz " << level (a, 1060.0) << "\n";
    CHECK (level (a, 1000.0) < 0.01);
    CHECK (level (a, 940.0) > 0.2 && level (a, 1060.0) > 0.2);
    ring->setParam (ring->paramIndex ("mix"), 0.0f);
    a = original;
    b = original;
    run (*ring, a, b);
    CHECK (a == original);

    // Lo-fi: 2 bits = tres niveles; 1000 Hz de muestreo = el valor se mantiene 48 muestras
    auto lofi = createEffect ("lofi");
    CHECK (lofi != nullptr);
    lofi->setParam (lofi->paramIndex ("bits"), 2.0f);
    lofi->setParam (lofi->paramIndex ("rate"), 1000.0f);
    lofi->prepare (sr, 512);
    a = original;
    b = original;
    run (*lofi, a, b);
    std::vector<float> levels;
    int changes = 0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        if (std::find (levels.begin(), levels.end(), a[i]) == levels.end())
            levels.push_back (a[i]);
        if (i > 0 && a[i] != a[i - 1])
            ++changes;
    }
    CHECK (levels.size() <= 3);
    CHECK (changes <= 1000);   // como mucho un cambio por cada muestra nueva (1000 por segundo)
    CHECK (a == b);
}

namespace
{
    /** Amplitud de una frecuencia (Goertzel). */
    double toneLevel (const std::vector<float>& x, double frequency, size_t from)
    {
        const double w = 2.0 * std::numbers::pi * frequency / sr;
        double s1 = 0.0, s2 = 0.0;
        for (size_t i = from; i < x.size(); ++i)
        {
            const double s0 = x[i] + 2.0 * std::cos (w) * s1 - s2;
            s2 = s1;
            s1 = s0;
        }
        const double power = s1 * s1 + s2 * s2 - 2.0 * std::cos (w) * s1 * s2;
        return std::sqrt (std::max (0.0, power)) / static_cast<double> (x.size() - from) * 2.0;
    }
}

TEST_CASE ("Efectos de voz: opciones, retardo del afinador y armonizador")
{
    auto tune = createEffect ("autotune");
    CHECK (tune != nullptr && std::string (tune->descriptor().category) == "Voz");
    const auto& keyInfo = tune->descriptor().params[0];
    CHECK (keyInfo.choices.size() == 12 && std::string (keyInfo.choices[9]) == "La");
    tune->setParam (0, 3.4f);
    CHECK_NEAR (tune->getParam (0), 3.0, 1e-6);   // las opciones se redondean
    tune->setParam (0, 0.0f);
    tune->prepare (sr, 512);
    CHECK (tune->latencySamples() == amt::dsp::PitchCorrector::latencyFor (sr, amt::dsp::VoiceType::medium));
    CHECK (createEffect ("reverb")->latencySamples() == 0);

    // Afinador en estéreo: los dos canales salen iguales (la voz se trata en mono)
    auto l = sine (445.0f, 0.3f, 48000), r = l;
    run (*tune, l, r);
    CHECK (std::equal (l.begin(), l.end(), r.begin()));

    // Armonizador en Do mayor, tercera arriba sobre un La: suenan La (440) y Do (523)
    auto harm = createEffect ("harmonizer");
    harm->prepare (sr, 512);
    auto hl = sine (440.0f, 0.3f, 96000), hr = hl;
    run (*harm, hl, hr);
    const double la = toneLevel (hl, 440.0, 48000), doNote = toneLevel (hl, 523.25, 48000), off = toneLevel (hl, 480.0, 48000);
    std::cout << "    armonizador: La " << la << ", Do " << doNote << ", fuera " << off << "\n";
    CHECK (la > 0.2 && doNote > 0.08 && off < 0.02);
    CHECK (harm->latencySamples() > 0);
}

TEST_CASE ("Efectos de voz: el de-esser rebaja las eses y no los graves")
{
    std::mt19937 rng (3);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    // "Ese": ruido filtrado alrededor de 7 kHz (diferencia de muestras = paso alto sencillo)
    std::vector<float> ess (48000);
    float previous = 0.0f;
    for (auto& v : ess)
    {
        const float n = noise (rng) * 0.25f;
        v = n - previous;
        previous = n;
    }
    auto de = createEffect ("deesser");
    de->setParam (de->paramIndex ("threshold"), -40.0f);
    de->prepare (sr, 512);
    auto el = ess, er = ess;
    run (*de, el, er);
    std::cout << "    eses: " << rms (ess, 24000) << " -> " << rms (el, 24000) << "\n";
    CHECK (rms (el, 24000) < 0.6f * rms (ess, 24000));

    auto de2 = createEffect ("deesser");
    de2->setParam (de2->paramIndex ("threshold"), -40.0f);
    de2->prepare (sr, 512);
    auto tl = sine (300.0f, 0.5f, 48000), tr = tl;
    const auto original = tl;
    run (*de2, tl, tr);
    float worst = 0.0f;
    for (size_t i = 0; i < tl.size(); ++i)
        worst = std::max (worst, std::abs (tl[i] - original[i]));
    std::cout << "    300 Hz: diferencia máxima " << worst << "\n";
    CHECK (worst < 1.0e-4f);   // graves + agudos sin tocar = la señal exacta
}

TEST_CASE ("Efectos de voz: el doblador abre el estéreo")
{
    auto d = createEffect ("doubler");
    d->prepare (sr, 512);
    auto l = sine (330.0f, 0.3f, 48000), r = l;
    run (*d, l, r);
    double diff = 0.0;
    for (size_t i = 24000; i < l.size(); ++i)
        diff += std::abs (l[i] - r[i]);
    CHECK (diff / 24000.0 > 0.01);
    d->setParam (d->paramIndex ("width"), 0.0f);
    d->reset();
    auto ml = sine (330.0f, 0.3f, 48000), mr = ml;
    run (*d, ml, mr);
    CHECK (std::equal (ml.begin(), ml.end(), mr.begin()));   // sin anchura, mono
}

TEST_CASE ("Limitador: ninguna muestra pasa del techo y declara su retardo")
{
    auto lim = createEffect ("limiter");
    CHECK (lim != nullptr);
    lim->setParam (lim->paramIndex ("ceiling"), -1.0f);
    lim->setParam (lim->paramIndex ("gain"), 12.0f);   // empuja la señal muy por encima del techo
    lim->prepare (sr, 512);
    const int latency = lim->latencySamples();
    CHECK (latency == 72);   // 1,5 ms a 48 kHz

    // Golpes de batería sintéticos (ataques instantáneos) y un tono
    std::vector<float> a (96000), b;
    for (size_t i = 0; i < a.size(); ++i)
    {
        const double t = static_cast<double> (i) / sr;
        const double hit = std::fmod (t, 0.25) < 0.01 ? 0.9 * std::exp (-std::fmod (t, 0.25) * 300.0) : 0.0;
        a[i] = static_cast<float> (0.3 * std::sin (2.0 * std::numbers::pi * 220.0 * t) + hit);
    }
    const auto input = a;
    b = a;
    run (*lim, a, b, 333);
    const float ceiling = std::pow (10.0f, -1.0f / 20.0f);
    float worst = 0.0f;
    for (float x : a)
        worst = std::max (worst, std::abs (x));
    std::cout << "    limitador: pico " << 20.0 * std::log10 (worst) << " dBFS (techo -1)\n";
    CHECK (worst <= ceiling * 1.0001f);

    // Sin pasar del techo no toca nada (solo retrasa)
    auto clean = createEffect ("limiter");
    clean->prepare (sr, 512);
    std::vector<float> c (4800), d;
    for (size_t i = 0; i < c.size(); ++i)
        c[i] = 0.25f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 440.0 * static_cast<double> (i) / sr));
    const auto original = c;
    d = c;
    run (*clean, c, d);
    double maxDiff = 0.0;
    for (size_t i = 72; i < c.size(); ++i)
        maxDiff = std::max (maxDiff, static_cast<double> (std::abs (c[i] - original[i - 72])));
    CHECK (maxDiff < 1.0e-6);
}

TEST_CASE ("Saturaciones: el retardo que declaran es el que tienen")
{
    // Muy bajito y con el tono abierto se portan casi como un filtro: el pico del impulso marca el retardo
    for (const char* id : { "overdrive", "distortion", "fuzz", "amp" })
    {
        auto fx = createEffect (id);
        REQUIRE (fx != nullptr);
        CHECK (fx->latencySamples() == 15);
        fx->prepare (48000.0, 256);
        // Un tono agudo que empieza de golpe: antes del retardo no puede salir nada apreciable
        std::vector<float> x (256, 0.0f);
        x[64] = 0.01f;
        fx->process (x.data(), x.data(), 256);
        size_t peak = 0;
        for (size_t i = 1; i < x.size(); ++i)
            if (std::abs (x[i]) > std::abs (x[peak]))
                peak = i;
        std::cout << "    " << id << ": pico en " << static_cast<int> (peak) - 64 << " muestras\n";
        CHECK (peak >= 64 + 15 && peak <= 64 + 15 + 8);     // los filtros de tono (causales) añaden unas pocas
    }
}

TEST_CASE ("Sobremuestreo x2: subir y bajar retrasa 15 muestras justas, sin medias")
{
    Oversampler2x o;
    std::vector<float> h;
    for (int i = 0; i < 64; ++i)
    {
        float two[2];
        o.up (i == 0 ? 1.0f : 0.0f, two);
        h.push_back (o.down (two));
    }
    for (int k = 0; k <= Oversampler2x::latency; ++k)       // simétrica alrededor de su retardo
        CHECK (std::abs (h[static_cast<size_t> (Oversampler2x::latency - k)] - h[static_cast<size_t> (Oversampler2x::latency + k)]) < 1.0e-6f);

    // Un tono medio sale igual, retrasado esas muestras
    o.reset();
    double error = 0.0;
    const auto x = sine (1000.0f, 0.5f, 4800);
    for (size_t i = 0; i < x.size(); ++i)
    {
        float two[2];
        o.up (x[i], two);
        const float y = o.down (two);
        if (i > 200)
            error = std::max (error, static_cast<double> (std::abs (y - x[i - Oversampler2x::latency])));
    }
    CHECK (error < 0.002);
}
