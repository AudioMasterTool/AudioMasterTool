#include "TestFramework.h"
#include "dsp/SubSynth.h"

#include <cmath>
#include <vector>

using amt::dsp::SubSynth;

namespace
{
    constexpr double sr = 48000.0;

    std::vector<float> render (SubSynth& s, double seconds)
    {
        std::vector<float> l (static_cast<size_t> (seconds * sr)), r (l.size());
        for (size_t at = 0; at < l.size(); at += 256)
            s.render (l.data() + at, r.data() + at, static_cast<int> (std::min<size_t> (256, l.size() - at)));
        return l;
    }

    /** Cruces por cero hacia arriba entre dos segundos. */
    double frequency (const std::vector<float>& v, double from, double to)
    {
        const auto a = static_cast<size_t> (from * sr), b = static_cast<size_t> (to * sr);
        double first = -1.0, last = -1.0;
        int count = 0;
        for (size_t i = a + 1; i < b; ++i)
            if (v[i - 1] < 0.0f && v[i] >= 0.0f)
            {
                const double at = static_cast<double> (i - 1) - v[i - 1] / static_cast<double> (v[i] - v[i - 1]);
                if (first < 0.0) first = at;
                last = at;
                ++count;
            }
        return count > 1 ? (count - 1) * sr / (last - first) : 0.0;
    }

    double level (const std::vector<float>& v, double from, double to)
    {
        double sum = 0.0;
        const auto a = static_cast<size_t> (from * sr), b = static_cast<size_t> (to * sr);
        for (size_t i = a; i < b; ++i)
            sum += static_cast<double> (v[i]) * v[i];
        return 10.0 * std::log10 (sum / static_cast<double> (b - a) + 1.0e-20);
    }

    /** Un seno limpio con el filtro abierto. */
    void plain (SubSynth& s)
    {
        s.prepare (sr);
        for (int i = 0; i < SubSynth::numParameters; ++i)
            s.setParam (i, SubSynth::parameters()[static_cast<size_t> (i)].defaultValue);
        s.setParam (SubSynth::osc1Wave, 3.0f);         // seno
        s.setParam (SubSynth::osc1Level, 1.0f);
        s.setParam (SubSynth::osc2Level, 0.0f);
        s.setParam (SubSynth::osc3Level, 0.0f);
        s.setParam (SubSynth::sub, 0.0f);
        s.setParam (SubSynth::noise, 0.0f);
        s.setParam (SubSynth::unison, 1.0f);
        s.setParam (SubSynth::cutoff, 18000.0f);
        s.setParam (SubSynth::filterEnv, 0.0f);
        s.setParam (SubSynth::attack, 1.0f);
        s.setParam (SubSynth::sustain, 1.0f);
    }
}

TEST_CASE ("Sintetizador: afinado, y la nota se desliza donde se le dice")
{
    SubSynth s;
    plain (s);
    s.noteOn (47, 1.0f);                              // Si
    CHECK_NEAR (frequency (render (s, 0.5), 0.1, 0.5), 123.471, 0.1);
    s.setNoteBend (47, -7.0f);                        // Mi
    CHECK_NEAR (frequency (render (s, 0.5), 0.2, 0.5), 82.407, 0.1);
}

TEST_CASE ("Sintetizador: el filtro, su envolvente y soltar la nota hacen lo suyo")
{
    SubSynth s;
    plain (s);
    s.setParam (SubSynth::cutoff, 200.0f);
    s.setParam (SubSynth::keyTrack, 0.0f);
    s.noteOn (96, 1.0f);                              // 2093 Hz
    const double closed = level (render (s, 0.4), 0.2, 0.4);
    s.allSoundOff();
    s.setParam (SubSynth::cutoff, 18000.0f);
    s.noteOn (96, 1.0f);
    const double open = level (render (s, 0.4), 0.2, 0.4);
    CHECK (closed < open - 20.0);
    s.noteOff (96);
    render (s, 3.0);
    CHECK (s.activeVoices() == 0);
}

TEST_CASE ("Sintetizador: todos los sonidos suenan, sin pasarse ni dejar basura, y se repiten iguales")
{
    CHECK (SubSynth::presets().size() >= 12);
    CHECK (SubSynth::parameters().size() == static_cast<size_t> (SubSynth::numParameters));
    for (size_t k = 0; k < SubSynth::presets().size(); ++k)
    {
        const auto play = [k]
        {
            SubSynth s;
            s.prepare (sr);
            s.loadPreset (static_cast<int> (k));
            s.setTransport (120.0, 0.0);
            for (const int note : { 48, 55, 60 })
                s.noteOn (note, 0.8f);
            auto v = render (s, 1.5);
            for (const int note : { 48, 55, 60 })
                s.noteOff (note);
            return v;
        };
        const auto a = play(), b = play();
        float peak = 0.0f;
        bool finite = true;
        for (const float x : a)
        {
            finite = finite && std::isfinite (x);
            peak = std::max (peak, std::abs (x));
        }
        CHECK (finite);
        CHECK (peak > 0.02f && peak < 4.0f);
        CHECK (a == b);
    }
}

TEST_CASE ("Sintetizador: en mono, repetir una nota empieza siempre igual y sin chasquido")
{
    SubSynth s;
    plain (s);
    s.setParam (SubSynth::mode, 1.0f);
    s.setParam (SubSynth::release, 200.0f);
    const auto hit = [&s] (double before)
    {
        s.noteOff (36);
        s.noteOn (36, 1.0f);
        auto v = render (s, before);
        return v;
    };
    s.noteOn (36, 1.0f);
    render (s, 0.2371);
    const auto a = hit (0.1234);
    const auto b = hit (0.3);
    double difference = 0.0, jump = 0.0;
    for (size_t i = 200; i < 5000; ++i)                  // pasado el fundido de la de antes
        difference = std::max (difference, static_cast<double> (std::abs (a[i] - b[i])));
    for (size_t i = 1; i < a.size(); ++i)
        jump = std::max (jump, static_cast<double> (std::abs (a[i] - a[i - 1])));
    CHECK (difference < 1.0e-6);
    CHECK (jump < 0.03);
}
