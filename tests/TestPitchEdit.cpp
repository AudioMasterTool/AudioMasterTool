#include "TestFramework.h"
#include "dsp/PitchDetector.h"
#include "dsp/PitchEdit.h"

#include <cmath>
#include <functional>
#include <numbers>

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
