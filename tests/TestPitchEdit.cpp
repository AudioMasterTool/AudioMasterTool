#include "TestFramework.h"
#include "dsp/PitchDetector.h"
#include "dsp/PitchEdit.h"

#include <cmath>
#include <functional>
#include <numbers>
#include <random>
#include <tuple>

using namespace amt::dsp;

namespace
{
    constexpr double sr = 48000.0;

    /** Voz sintética: frecuencia en función del tiempo (0 = silencio). */
    std::vector<float> voice (double seconds, const std::function<double (double)>& frequency)
    {
        std::vector<float> out (static_cast<size_t> (seconds * sr), 0.0f);
        double phase = 0.0, envelope = 0.0;
        for (size_t i = 0; i < out.size(); ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const double f = frequency (t);
            envelope += ((f > 0.0 ? 1.0 : 0.0) - envelope) * 0.002;   // ataques y caídas de ~10 ms
            if (f > 0.0)
            {
                phase += f / sr;
                phase -= std::floor (phase);
            }
            double v = 0.0;
            for (int h = 1; h <= 8; ++h)
                v += std::pow (0.6, h - 1) * std::sin (2.0 * std::numbers::pi * h * phase);
            out[i] = static_cast<float> (0.25 * v * envelope);
        }
        return out;
    }

    double pitchAt (const std::vector<float>& x, double t)
    {
        PitchDetector d;
        d.prepare (sr, 80.0, 1000.0);
        const int w = d.getWindowSize();
        const auto start = static_cast<size_t> (t * sr);
        if (start + static_cast<size_t> (w) > x.size())
            return 0.0;
        const auto r = d.process (x.data() + start);
        return r.valid ? r.frequency : 0.0;
    }

    double cents (double f, double reference) { return 1200.0 * std::log2 (f / reference); }

    // Tres notas: La2 (220), Si2 (246,94) y Sol2 (196) con silencios entre ellas; la primera, desafinada
    double melody (double t)
    {
        if (t >= 0.1 && t < 0.7) return 220.0 * std::pow (2.0, 0.3 / 12.0);   // 30 cents alta
        if (t >= 0.9 && t < 1.5) return 246.94;
        if (t >= 1.7 && t < 2.3) return 196.0;
        return 0.0;
    }
}

TEST_CASE ("Afinación a mano: tono y notas de una toma")
{
    const auto take = voice (2.5, melody);
    const auto track = analysePitch (take.data(), take.size(), sr, VoiceType::low);
    CHECK (track.hop == 240);
    const auto notes = segmentNotes (track);
    std::cout << "    " << notes.size() << " notas:";
    for (const auto& n : notes)
        std::cout << " [" << n.start / sr << "-" << n.end / sr << " s, " << n.midi << "]";
    std::cout << "\n";
    CHECK (notes.size() == 3);
    if (notes.size() != 3)
        return;
    CHECK_NEAR (notes[0].midi, 57.3, 0.05);
    CHECK_NEAR (notes[1].midi, 59.0, 0.05);
    CHECK_NEAR (notes[2].midi, 55.0, 0.05);
    CHECK_NEAR (notes[0].start / sr, 0.1, 0.03);
    CHECK_NEAR (notes[0].end / sr, 0.7, 0.03);
    CHECK_NEAR (shiftToNearestSemitone (notes[0]), -0.3, 0.05);

    // Un glissando no se parte en trocitos de menos de 50 ms
    const auto slide = voice (1.2, [] (double t) { return t > 0.1 && t < 1.1 ? 200.0 * std::pow (2.0, (t - 0.1) / 2.0) : 0.0; });
    const auto slideNotes = segmentNotes (analysePitch (slide.data(), slide.size(), sr, VoiceType::low));
    for (const auto& n : slideNotes)
        CHECK (n.end - n.start >= static_cast<std::int64_t> (0.05 * sr) - 240);
}

TEST_CASE ("Afinación a mano: mover una nota, aplanar el vibrato y no tocar lo demás")
{
    const auto take = voice (2.5, melody);
    const auto track = analysePitch (take.data(), take.size(), sr, VoiceType::low);
    const auto notes = segmentNotes (track);
    CHECK (notes.size() == 3);
    if (notes.size() != 3)
        return;

    // Sin cambios: idéntica
    CHECK (renderPitchEdit (take.data(), take.size(), sr, track, notes, {}) == take);

    // La primera a su sitio (-30 cents) y la tercera un tono arriba (+2)
    std::vector<NoteEdit> edits (3);
    edits[0].shift = shiftToNearestSemitone (notes[0]);
    edits[2].shift = 2.0;
    const auto out = renderPitchEdit (take.data(), take.size(), sr, track, notes, edits);
    CHECK (out.size() == take.size());
    const double first = pitchAt (out, 0.4), third = pitchAt (out, 2.0);
    std::cout << "    nota 1: " << first << " Hz (" << cents (first, 220.0) << " cents de La), nota 3: " << third << " Hz\n";
    CHECK (std::abs (cents (first, 220.0)) < 3.0);
    CHECK (std::abs (cents (third, 220.0)) < 3.0);   // Sol + 2 semitonos = La
    // La segunda no se toca (tramo con tono distinto, separado por silencios)
    bool same = true;
    for (size_t i = static_cast<size_t> (0.95 * sr); i < static_cast<size_t> (1.45 * sr); ++i)
        same = same && out[i] == take[i];
    CHECK (same);
    // Misma duración y volumen parecido
    auto rms = [] (const std::vector<float>& x, double a, double b)
    {
        double e = 0.0;
        for (size_t i = static_cast<size_t> (a * sr); i < static_cast<size_t> (b * sr); ++i)
            e += static_cast<double> (x[i]) * x[i];
        return std::sqrt (e / ((b - a) * sr));
    };
    CHECK (std::abs (20.0 * std::log10 (rms (out, 1.8, 2.2) / rms (take, 1.8, 2.2))) < 1.5);

    // Vibrato de ±50 cents: aplanado del todo queda casi recto
    const auto vib = voice (1.5, [] (double t) { return t > 0.1 && t < 1.4 ? 300.0 * std::pow (2.0, 0.5 * std::sin (2.0 * std::numbers::pi * 5.5 * t) / 12.0) : 0.0; });
    const auto vibTrack = analysePitch (vib.data(), vib.size(), sr, VoiceType::medium);
    const auto vibNotes = segmentNotes (vibTrack);
    CHECK (vibNotes.size() == 1);
    std::vector<NoteEdit> flat (vibNotes.size());
    for (auto& e : flat)
        e.flatten = 1.0;
    const auto flattened = renderPitchEdit (vib.data(), vib.size(), sr, vibTrack, vibNotes, flat);
    double worst = 0.0, worstBefore = 0.0;
    for (double t = 0.3; t < 1.2; t += 0.013)
    {
        if (const double f = pitchAt (flattened, t); f > 0.0)
            worst = std::max (worst, std::abs (cents (f, 300.0)));
        if (const double f = pitchAt (vib, t); f > 0.0)
            worstBefore = std::max (worstBefore, std::abs (cents (f, 300.0)));
    }
    std::cout << "    vibrato: " << worstBefore << " cents antes, " << worst << " después de aplanar\n";
    CHECK (worstBefore > 35.0);
    CHECK (worst < 8.0);
}


namespace
{
    /** Voz con formantes (vocal), vibrato, temblor y aire: más parecida a una voz real que una suma de armónicos. */
    struct Vowel { double f1, f2, f3; };

    std::vector<float> sungVowel (double seconds, double f0, const Vowel& v, double vibratoCents, double breath, unsigned seed)
    {
        std::vector<float> out (static_cast<size_t> (seconds * sr), 0.0f);
        std::minstd_rand rng (seed);
        std::normal_distribution<double> noise (0.0, 1.0);
        auto formantGain = [&v] (double f)
        {
            double g = 0.0;
            for (const auto& [centre, width, level] : { std::tuple { v.f1, 80.0, 1.0 }, std::tuple { v.f2, 100.0, 0.5 }, std::tuple { v.f3, 140.0, 0.25 } })
                g += level / (1.0 + std::pow ((f - centre) / (0.5 * width), 2.0));
            return 0.05 + g;
        };
        double phase = 0.0, jitter = 0.0, breathState = 0.0;
        const int harmonics = static_cast<int> (5000.0 / f0);
        std::vector<double> voiced (out.size()), air (out.size());
        for (size_t i = 0; i < out.size(); ++i)
        {
            const double t = static_cast<double> (i) / sr;
            jitter = 0.999 * jitter + 0.001 * noise (rng) * 8.0;                       // deriva lenta de ±unos cents
            const double cents = vibratoCents * std::sin (2.0 * std::numbers::pi * 5.5 * t) + jitter;
            const double f = f0 * std::pow (2.0, cents / 1200.0);
            phase += f / sr;
            phase -= std::floor (phase);
            double x = 0.0;
            for (int h = 1; h <= harmonics; ++h)
                x += formantGain (h * f) / h * std::sin (2.0 * std::numbers::pi * h * phase);
            breathState = 0.7 * breathState + 0.3 * noise (rng);                       // aire: ruido algo filtrado
            voiced[i] = x;
            air[i] = breathState;
        }
        // El aire, 'breath' veces el nivel (RMS) de la parte con tono
        double voicedEnergy = 0.0, airEnergy = 0.0;
        for (size_t i = 0; i < out.size(); ++i)
        {
            voicedEnergy += voiced[i] * voiced[i];
            airEnergy += air[i] * air[i];
        }
        const double voicedGain = 0.1 / std::sqrt (voicedEnergy / static_cast<double> (out.size()));
        const double airGain = breath * 0.1 / std::sqrt (airEnergy / static_cast<double> (out.size()));
        for (size_t i = 0; i < out.size(); ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const double env = std::min (1.0, t / 0.03) * std::min (1.0, (seconds - t) / 0.03);
            out[i] = static_cast<float> (env * (voicedGain * voiced[i] + airGain * air[i]));
        }
        return out;
    }
}

TEST_CASE ("Afinación a mano: voces con formantes, vibrato y aire sin errores de octava")
{
    const Vowel a { 750.0, 1200.0, 2600.0 }, i { 300.0, 2300.0, 3000.0 }, u { 320.0, 800.0, 2400.0 };
    struct Case { double f0; Vowel vowel; VoiceType voice; double breath; };
    int total = 0, right = 0, octave = 0, unvoiced = 0;
    // Aire de -20 dB a -10 dB respecto a la voz
    for (const auto& c : { Case { 98.0, a, VoiceType::low, 0.1 }, Case { 110.0, u, VoiceType::low, 0.2 },
                           Case { 147.0, i, VoiceType::low, 0.15 }, Case { 110.0, i, VoiceType::low, 0.1 }, Case { 131.0, u, VoiceType::low, 0.2 }, Case { 165.0, i, VoiceType::medium, 0.15 }, Case { 196.0, a, VoiceType::medium, 0.2 },
                           Case { 262.0, i, VoiceType::medium, 0.15 }, Case { 330.0, u, VoiceType::medium, 0.3 },
                           Case { 440.0, a, VoiceType::high, 0.2 }, Case { 587.0, i, VoiceType::high, 0.2 },
                           Case { 784.0, a, VoiceType::high, 0.15 } })
    {
        const auto x = sungVowel (1.2, c.f0, c.vowel, 40.0, c.breath, static_cast<unsigned> (c.f0));
        const auto track = analysePitch (x.data(), x.size(), sr, c.voice);
        int caseTotal = 0, caseRight = 0;
        // Solo la parte estable (sin los 50 ms de los bordes)
        const auto from = static_cast<size_t> (0.05 * sr / track.hop), to = static_cast<size_t> (1.15 * sr / track.hop);
        const double target = 69.0 + 12.0 * std::log2 (c.f0 / 440.0);
        for (size_t k = from; k < std::min (to, track.midi.size()); ++k)
        {
            ++caseTotal;
            const float m = track.midi[k];
            if (m < 0.0f)
                ++unvoiced;
            else if (std::abs (m - target) <= 0.6)      // vibrato de ±40 cents incluido
                ++caseRight;
            else if (std::abs (std::abs (m - target) - 12.0) < 1.0 || std::abs (std::abs (m - target) - 19.0) < 1.0)
                ++octave;
        }
        std::cout << "    " << c.f0 << " Hz: " << 100.0 * caseRight / std::max (1, caseTotal) << " % de tramas bien\n";
        total += caseTotal;
        right += caseRight;
    }
    std::cout << "    total " << 100.0 * right / total << " % bien, " << octave << " tramas con error de octava, "
              << unvoiced << " sin tono\n";
    CHECK (right > 0.97 * total);
    CHECK (octave < total / 100);
}
