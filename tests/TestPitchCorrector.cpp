#include "TestFramework.h"
#include "dsp/PitchCorrector.h"
#include "dsp/PitchDetector.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>

using namespace amt::dsp;

namespace
{
    constexpr double sr = 48000.0;

    /** Tono con armónicos (parecido a una vocal) de frecuencia variable. */
    std::vector<float> harmonicTone (double seconds, const std::function<double (double)>& frequency, double start = 0.0)
    {
        std::vector<float> out (static_cast<size_t> (seconds * sr), 0.0f);
        double phase = 0.0;
        for (size_t i = 0; i < out.size(); ++i)
        {
            const double t = static_cast<double> (i) / sr;
            if (t < start)
                continue;
            phase += frequency (t) / sr;
            phase -= std::floor (phase);
            double v = 0.0;
            for (int h = 1; h <= 8; ++h)
                v += std::pow (0.6, h - 1) * std::sin (2.0 * std::numbers::pi * h * phase);
            out[i] = static_cast<float> (0.3 * v * std::min (1.0, (t - start) / 0.01));
        }
        return out;
    }

    std::vector<float> run (PitchCorrector& pc, const std::vector<float>& in, int block = 256)
    {
        std::vector<float> out (in.size());
        for (size_t i = 0; i < in.size(); i += static_cast<size_t> (block))
        {
            const int n = static_cast<int> (std::min<size_t> (static_cast<size_t> (block), in.size() - i));
            pc.process (in.data() + i, out.data() + i, n);
        }
        return out;
    }

    /** Tono medido (Hz) en una ventana que empieza en 'from' segundos (0 si no hay tono claro). */
    double measure (const std::vector<float>& x, double from)
    {
        PitchDetector d;
        d.prepare (sr, 100.0, 2000.0);
        const auto start = static_cast<size_t> (from * sr);
        if (start + static_cast<size_t> (d.getWindowSize()) > x.size())
            return 0.0;
        const auto r = d.process (x.data() + start);
        return r.valid ? r.frequency : 0.0;
    }

    double cents (double f, double reference) { return 1200.0 * std::log2 (f / reference); }

    PitchCorrector make (PitchCorrector::Settings s)
    {
        PitchCorrector pc;
        pc.setSettings (s);
        pc.prepare (sr, 512);
        return pc;
    }
}

TEST_CASE ("Afinador: escalas, nota más cercana y grados")
{
    const auto cMajor = scalePitchClasses (0, ScaleType::major);
    CHECK (cMajor[0] && cMajor[2] && cMajor[4] && ! cMajor[1] && ! cMajor[6]);
    const auto aMinorPent = scalePitchClasses (9, ScaleType::minorPentatonic);   // La Do Re Mi Sol
    CHECK (aMinorPent[9] && aMinorPent[0] && aMinorPent[2] && aMinorPent[4] && aMinorPent[7] && ! aMinorPent[11]);
    CHECK (nearestScaleNote (69.4, cMajor, -1, 0.15) == 69);
    CHECK (nearestScaleNote (70.6, cMajor, -1, 0.15) == 71);           // La# → Si
    CHECK (nearestScaleNote (70.05, cMajor, 69, 0.15) == 69);         // histéresis: sigue en La un poco pasada la mitad
    CHECK (nearestScaleNote (70.05, cMajor, -1, 0.15) == 71);
    CHECK (nearestScaleNote (70.8, cMajor, 69, 0.15) == 71);
    CHECK (moveInScale (69, 2, cMajor) == 72);                         // La → Do (tercera)
    CHECK (moveInScale (60, 4, cMajor) == 67);                         // Do → Sol (quinta)
    CHECK (moveInScale (60, -2, cMajor) == 57);                        // Do → La (tercera abajo)
    CHECK (std::string (scaleTypeName (ScaleType::blues)) == "Blues");
}

TEST_CASE ("Afinador: corrige una nota desafinada (445 Hz -> 440 Hz) y respeta la tonalidad")
{
    PitchCorrector::Settings s;
    s.speedMs = 0.0;
    auto pc = make (s);
    const auto out = run (pc, harmonicTone (2.0, [] (double) { return 445.0; }));
    const double f = measure (out, 1.5);
    std::cout << "    445 Hz -> " << f << " Hz (" << cents (f, 440.0) << " cents de La)\n";
    CHECK (std::abs (cents (f, 440.0)) < 5.0);
    CHECK (std::abs (pc.outputHz() - 440.0) < 1.0);

    // 430 Hz en La bemol mayor: el La no está en la escala → Sol# (415,3 Hz)
    s.key = 8;
    s.scale = ScaleType::major;
    auto pc2 = make (s);
    const auto out2 = run (pc2, harmonicTone (2.0, [] (double) { return 430.0; }));
    const double f2 = measure (out2, 1.5);
    std::cout << "    430 Hz en Lab mayor -> " << f2 << " Hz\n";
    CHECK (std::abs (cents (f2, 415.305)) < 5.0);
}

TEST_CASE ("Afinador: transposición, armonía y formante")
{
    PitchCorrector::Settings s;
    s.speedMs = 0.0;
    s.transpose = 12.0;
    auto up = make (s);
    const auto tone = harmonicTone (2.0, [] (double) { return 440.0; });
    const double f = measure (run (up, tone), 1.5);
    std::cout << "    +12 semitonos: " << f << " Hz\n";
    CHECK (std::abs (cents (f, 880.0)) < 8.0);

    // Tercera en Do mayor sobre un La: Do (523,25 Hz)
    PitchCorrector::Settings h;
    h.speedMs = 0.0;
    h.scale = ScaleType::major;
    h.harmonySteps = 2;
    auto harmony = make (h);
    const double fh = measure (run (harmony, tone), 1.5);
    std::cout << "    tercera en Do mayor: " << fh << " Hz\n";
    CHECK (std::abs (cents (fh, 523.251)) < 8.0);

    // El formante cambia el timbre, no el tono
    PitchCorrector::Settings fm;
    fm.speedMs = 0.0;
    fm.formant = 4.0;
    auto formant = make (fm);
    const double ff = measure (run (formant, tone), 1.5);
    std::cout << "    formante +4: " << ff << " Hz\n";
    CHECK (std::abs (cents (ff, 440.0)) < 8.0);
}

TEST_CASE ("Afinador: velocidad de corrección y vibrato")
{
    // Lento (300 ms): al principio suena casi lo cantado y al final, afinado
    PitchCorrector::Settings s;
    s.speedMs = 300.0;
    auto slow = make (s);
    const auto out = run (slow, harmonicTone (3.0, [] (double) { return 452.0; }, 0.2));
    const double latency = slow.latencySamples() / sr;
    const double early = measure (out, 0.2 + latency + 0.06);
    const double late = measure (out, 2.5);
    std::cout << "    452 Hz a 300 ms: al empezar " << early << " Hz, al final " << late << " Hz\n";
    CHECK (std::abs (cents (early, 452.0)) < std::abs (cents (early, 440.0)));
    CHECK (std::abs (cents (late, 440.0)) < 5.0);

    // Instantáneo con vibrato de ±40 cents a 5 Hz: plano (efecto "Cher"). Las marcas de análisis
    // siguen el periodo real medido, así que el retraso de la estimación no pasa a la salida.
    PitchCorrector::Settings c;
    c.speedMs = 0.0;
    auto hard = make (c);
    const auto vib = run (hard, harmonicTone (3.0, [] (double t) { return 440.0 * std::pow (2.0, 0.4 * std::sin (2.0 * std::numbers::pi * 5.0 * t) / 12.0); }));
    double worst = 0.0;
    for (double t = 1.0; t < 2.8; t += 0.023)
        if (const double f = measure (vib, t); f > 0.0)
            worst = std::max (worst, std::abs (cents (f, 440.0)));
    std::cout << "    vibrato ±40 cents a velocidad 0: desviación máxima " << worst << " cents\n";
    CHECK (worst < 3.0);
}

TEST_CASE ("Afinador: el retardo declarado es el real, silencio y bloques sueltos")
{
    PitchCorrector::Settings s;
    auto pc = make (s);
    const int latency = pc.latencySamples();
    CHECK (latency == PitchCorrector::latencyFor (sr, VoiceType::medium));
    CHECK (latency > 0 && latency < static_cast<int> (0.05 * sr));   // menos de 50 ms

    // Un tono que empieza a 0,5 s sale a 0,5 s + retardo (±2 periodos)
    const auto tone = harmonicTone (1.5, [] (double) { return 220.0; }, 0.5);
    std::vector<float> dry (tone.size());
    std::vector<float> out (tone.size());
    for (size_t i = 0; i < tone.size(); i += 333)
    {
        const int n = static_cast<int> (std::min<size_t> (333, tone.size() - i));
        pc.process (tone.data() + i, out.data() + i, n, dry.data() + i);
    }
    auto onset = [] (const std::vector<float>& x)
    {
        for (size_t i = 0; i < x.size(); ++i)
            if (std::abs (x[i]) > 0.05f)
                return static_cast<double> (i) / sr;
        return -1.0;
    };
    const double expected = 0.5 + latency / sr;
    std::cout << "    retardo " << latency << " muestras (" << latency / sr * 1000.0 << " ms); entrada a "
              << onset (out) << " s (esperado " << expected << " s), seco retrasado a " << onset (dry) << " s\n";
    // (el tono entra con una rampa de 10 ms: se compara con la entrada retrasada)
    CHECK (std::abs (onset (dry) - expected) < 0.005);
    CHECK (std::abs (onset (out) - onset (dry)) < 2.0 / 220.0);

    // Silencio: silencio, sin valores raros
    PitchCorrector quiet = make (s);
    std::vector<float> silence (48000, 0.0f);
    const auto result = run (quiet, silence);
    bool finite = true;
    float peak = 0.0f;
    for (float v : result)
    {
        finite = finite && std::isfinite (v);
        peak = std::max (peak, std::abs (v));
    }
    CHECK (finite && peak == 0.0f);

    // Cambiar el tipo de voz cambia el retardo
    s.voice = VoiceType::high;
    pc.setSettings (s);
    CHECK (pc.latencySamples() == PitchCorrector::latencyFor (sr, VoiceType::high) && pc.latencySamples() < latency);
}

TEST_CASE ("Afinador: efecto Cher en voz que cambia deprisa (glissando y vibrato amplio)")
{
    // Lo que distingue el efecto: en vez de deslizarse, la voz salta de semitono en semitono y,
    // entre salto y salto, queda plana. Un glissando de una octava en 2 s debe salir en escalera.
    PitchCorrector::Settings c;
    c.speedMs = 0.0;
    auto hard = make (c);
    const auto glide = run (hard, harmonicTone (2.6, [] (double t) { return 200.0 * std::pow (2.0, std::clamp (t - 0.3, 0.0, 2.0) / 2.0); }));
    int frames = 0, onNote = 0;
    for (double t = 0.4; t < 2.4; t += 0.01)
        if (const double f = measure (glide, t); f > 0.0)
        {
            ++frames;
            const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
            onNote += std::abs (midi - std::round (midi)) * 100.0 < 10.0 ? 1 : 0;
        }
    std::cout << "    glissando: " << onNote << " de " << frames << " tramas a menos de 10 cents de una nota\n";
    CHECK (frames > 150);
    CHECK (onNote >= frames * 85 / 100);   // sin corregir, solo ~20 % caería ahí

    // Vibrato de ±45 cents a 6,5 Hz (amplio y rápido, sin llegar a la nota vecina): sale plano
    auto hard2 = make (c);
    const auto vib = run (hard2, harmonicTone (2.5, [] (double t) { return 329.63 * std::pow (2.0, 0.45 * std::sin (2.0 * std::numbers::pi * 6.5 * t) / 12.0); }));
    double worst = 0.0;
    for (double t = 0.8; t < 2.3; t += 0.017)
        if (const double f = measure (vib, t); f > 0.0)
            worst = std::max (worst, std::abs (cents (f, 329.63)));
    std::cout << "    vibrato ±45 cents a 6,5 Hz: desviación máxima " << worst << " cents\n";
    CHECK (worst < 8.0);
}
