#include "TestFramework.h"
#include "dsp/DrumSynth.h"
#include "transcription/DrumTranscription.h"

#include <cmath>
#include <numbers>
#include <map>
#include <random>

using namespace amt;
using namespace amt::transcription;

namespace
{
    constexpr double sampleRate = 44100.0;

    struct Truth { double time; DrumClass type; };

    struct Render
    {
        std::vector<float> audio;
        std::vector<Truth> truth;
    };

    /**
        Ritmo de rock con el kit sintetizado: charles en corcheas (abierto en la última del
        compás 4), bombo en 1, 3 y «y» del 3, caja en 2 y 4, plato en el primer tiempo de los
        compases 1 y 5. 'pitch' cambia la afinación de todo el kit (para no probar solo con las
        plantillas exactas) y 'bleed' añade un bajo y una nota aguda de fondo, como los restos
        que deja el separador.
    */
    Render renderGroove (dsp::KitStyle style, double pitch, double bleed)
    {
        const double beat = 60.0 / 100.0, eighth = beat / 2.0;
        const int bars = 8;
        Render r;
        r.audio.assign (static_cast<size_t> ((bars * 4 * beat + 3.0) * sampleRate), 0.0f);

        std::map<DrumClass, std::vector<float>> sounds;
        const std::pair<DrumClass, dsp::DrumSound> kit[] { { DrumClass::kick, dsp::DrumSound::kick }, { DrumClass::snare, dsp::DrumSound::snare },
                                                           { DrumClass::hatClosed, dsp::DrumSound::hatClosed }, { DrumClass::hatOpen, dsp::DrumSound::hatOpen },
                                                           { DrumClass::crash, dsp::DrumSound::crash } };
        for (const auto& [type, sound] : kit)
        {
            auto s = dsp::synthesiseDrum (sound, style, sampleRate);
            if (pitch != 1.0)
            {
                std::vector<float> shifted;
                for (double p = 0.0; p + 1.0 < static_cast<double> (s.size()); p += pitch)
                {
                    const auto i = static_cast<size_t> (p);
                    const auto f = static_cast<float> (p - static_cast<double> (i));
                    shifted.push_back (s[i] * (1.0f - f) + s[i + 1] * f);
                }
                s = std::move (shifted);
            }
            sounds[type] = std::move (s);
        }

        std::mt19937 rng (7);
        std::uniform_real_distribution<float> velocity (0.7f, 1.0f);
        auto add = [&] (double time, DrumClass type, float gain)
        {
            const auto& s = sounds[type];
            const auto offset = static_cast<size_t> (time * sampleRate);
            for (size_t i = 0; i < s.size() && offset + i < r.audio.size(); ++i)
                r.audio[offset + i] += gain * s[i];
            r.truth.push_back ({ time, type });
        };
        for (int bar = 0; bar < bars; ++bar)
        {
            const double start = 0.5 + bar * 4 * beat;
            for (int e = 0; e < 8; ++e)
            {
                const double t = start + e * eighth;
                if (bar % 4 == 0 && e == 0)
                    add (t, DrumClass::crash, velocity (rng));
                else if (bar % 4 == 3 && e == 7)
                    add (t, DrumClass::hatOpen, velocity (rng) * 0.8f);
                else
                    add (t, DrumClass::hatClosed, velocity (rng) * 0.6f);
                if (e == 0 || e == 4 || e == 5)
                    add (t, DrumClass::kick, velocity (rng));
                if (e == 2 || e == 6)
                    add (t, DrumClass::snare, velocity (rng));
            }
        }
        std::normal_distribution<float> noise (0.0f, 0.0005f);
        for (size_t i = 0; i < r.audio.size(); ++i)
        {
            r.audio[i] += noise (rng);
            if (bleed > 0.0)
            {
                const double t = static_cast<double> (i) / sampleRate;
                const double f = static_cast<int> (t / (4 * beat)) % 2 != 0 ? 55.0 : 73.4;
                r.audio[i] += static_cast<float> (bleed * (std::sin (2.0 * std::numbers::pi * f * t) + 0.5 * std::sin (4.0 * std::numbers::pi * f * t)
                                                           + 0.3 * std::sin (2.0 * std::numbers::pi * 660.0 * t) * std::sin (std::numbers::pi * t)));
            }
        }
        return r;
    }

    struct Accuracy { int tp = 0, fp = 0, fn = 0; double f() const { return tp == 0 ? 0.0 : 2.0 * tp / (2.0 * tp + fp + fn); } };

    /** Aciertos con ±30 ms; 'merge' cuenta las clases dadas como una sola (charles abierto/cerrado). */
    Accuracy evaluate (const std::vector<Truth>& truth, const std::vector<DrumHit>& hits, std::initializer_list<DrumClass> classes)
    {
        auto in = [&] (DrumClass c) { for (auto x : classes) if (x == c) return true; return false; };
        Accuracy s;
        std::vector<bool> used (hits.size(), false);
        for (const auto& t : truth)
        {
            if (! in (t.type))
                continue;
            int best = -1;
            double bestDistance = 0.03;
            for (size_t i = 0; i < hits.size(); ++i)
                if (! used[i] && in (hits[i].type) && std::abs (hits[i].time - t.time) < bestDistance)
                {
                    bestDistance = std::abs (hits[i].time - t.time);
                    best = static_cast<int> (i);
                }
            if (best >= 0) { used[static_cast<size_t> (best)] = true; ++s.tp; }
            else ++s.fn;
        }
        for (size_t i = 0; i < hits.size(); ++i)
            if (in (hits[i].type) && ! used[i])
                ++s.fp;
        return s;
    }
}

TEST_CASE ("Batería: bombo, caja y charles con los tres kits")
{
    for (auto style : { dsp::KitStyle::acoustic, dsp::KitStyle::tr808, dsp::KitStyle::tr909 })
    {
        const auto r = renderGroove (style, 1.0, 0.0);
        const auto acts = analyseDrums (r.audio.data(), r.audio.size(), sampleRate);
        REQUIRE (acts.frames > 0);
        const auto hits = decodeDrums (acts, {});
        CHECK (evaluate (r.truth, hits, { DrumClass::kick }).f() >= 0.95);
        CHECK (evaluate (r.truth, hits, { DrumClass::snare }).f() >= 0.95);
        CHECK (evaluate (r.truth, hits, { DrumClass::hatClosed, DrumClass::hatOpen, DrumClass::crash }).f() >= 0.95);
        // Abierto frente a cerrado: los cerrados casi todos bien y algún abierto encontrado
        CHECK (evaluate (r.truth, hits, { DrumClass::hatClosed }).f() >= 0.9);
        CHECK (evaluate (r.truth, hits, { DrumClass::hatOpen }).tp >= 1);
    }
}

TEST_CASE ("Batería: kit desafinado y restos de bajo")
{
    for (double pitch : { 0.8, 1.25 })
        for (double bleed : { 0.0, 0.05 })
        {
            const auto r = renderGroove (dsp::KitStyle::tr808, pitch, bleed);
            const auto hits = decodeDrums (analyseDrums (r.audio.data(), r.audio.size(), sampleRate), {});
            CHECK (evaluate (r.truth, hits, { DrumClass::kick }).f() >= 0.75);
            CHECK (evaluate (r.truth, hits, { DrumClass::snare }).f() >= 0.9);
            CHECK (evaluate (r.truth, hits, { DrumClass::hatClosed, DrumClass::hatOpen, DrumClass::crash }).f() >= 0.9);
        }
}

TEST_CASE ("Batería: silencio y golpes sueltos")
{
    std::vector<float> silence (static_cast<size_t> (sampleRate * 2.0), 0.0f);
    CHECK (decodeDrums (analyseDrums (silence.data(), silence.size(), sampleRate), {}).empty());
    CHECK (analyseDrums (nullptr, 0, sampleRate).frames == 0);

    // Un bombo solo y una caja sola, cada uno en su grabación
    for (auto [sound, expected] : { std::pair { dsp::DrumSound::kick, DrumClass::kick }, std::pair { dsp::DrumSound::snare, DrumClass::snare } })
    {
        std::vector<float> audio (static_cast<size_t> (sampleRate * 2.0), 0.0f);
        for (double t : { 0.3, 0.9, 1.5 })
        {
            const auto s = dsp::synthesiseDrum (sound, dsp::KitStyle::acoustic, sampleRate);
            const auto offset = static_cast<size_t> (t * sampleRate);
            for (size_t i = 0; i < s.size() && offset + i < audio.size(); ++i)
                audio[offset + i] += s[i];
        }
        const auto counts = countDrumHits (decodeDrums (analyseDrums (audio.data(), audio.size(), sampleRate), {}));
        CHECK (counts[static_cast<size_t> (expected)] == 3);
        CHECK (counts[static_cast<size_t> (DrumClass::snare)] + counts[static_cast<size_t> (DrumClass::kick)] == 3);
    }
}

TEST_CASE ("Batería: la sensibilidad sube o baja los golpes y se puede cancelar")
{
    const auto r = renderGroove (dsp::KitStyle::acoustic, 1.0, 0.05);
    const auto acts = analyseDrums (r.audio.data(), r.audio.size(), sampleRate);
    DrumDecodeOptions low, high;
    low.sensitivity = 0.0;
    high.sensitivity = 1.0;
    CHECK (decodeDrums (acts, low).size() <= decodeDrums (acts, high).size());

    DrumDecodeOptions noOpen;
    noOpen.openHats = false;
    noOpen.cymbals = false;
    const auto counts = countDrumHits (decodeDrums (acts, noOpen));
    CHECK (counts[static_cast<size_t> (DrumClass::hatOpen)] == 0);
    CHECK (counts[static_cast<size_t> (DrumClass::crash)] == 0);

    int calls = 0;
    const auto cancelled = analyseDrums (r.audio.data(), r.audio.size(), sampleRate, [&calls] (double) { return ++calls < 2; });
    CHECK (cancelled.frames == 0);

    CHECK (drumClassNote (DrumClass::kick) == 36);
    CHECK (drumClassNote (DrumClass::hatOpen) == 46);
}
