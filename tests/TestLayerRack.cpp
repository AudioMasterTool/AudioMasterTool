// Reparto del teclado entre varios instrumentos cargados a la vez.
#include "TestFramework.h"
#include "instruments/LayerRack.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace amt::instruments;

namespace
{
    /** Instrumento falso: apunta notas y controles, y da una señal constante. */
    struct Probe final : Instrument
    {
        std::vector<std::string>& log;
        float level;
        Probe (std::vector<std::string>& l, float v) : log (l), level (v) {}
        Kind kind() const noexcept override { return Kind::builtin; }
        juce::String name() const override { return "sonda"; }
        void prepare (double, int) override {}
        void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
        {
            for (int ch = 0; ch < out.getNumChannels(); ++ch)
                juce::FloatVectorOperations::fill (out.getWritePointer (ch), level, out.getNumSamples());
            for (const auto m : midi)
            {
                char b[32];
                std::snprintf (b, sizeof b, "%02x %d %d", m.data[0], m.data[1], m.numBytes > 2 ? m.data[2] : 0);
                log.push_back (b);
            }
        }
    };

    struct Setup
    {
        LayerRack rack;
        std::vector<std::string> a, b;
        float lastOutput = 0.0f;

        Setup()
        {
            rack.prepare (48000.0, 64);
            rack.host (0).setInstrument (std::make_unique<Probe> (a, 0.25f)).reset();
            rack.host (1).setInstrument (std::make_unique<Probe> (b, 0.5f)).reset();
            rack.host (0).setGain (1.0f);
            rack.host (1).setGain (1.0f);
            run ({});
            run ({});
            a.clear();
            b.clear();
        }

        void run (std::initializer_list<std::array<int, 3>> messages)
        {
            juce::MidiBuffer buffer;
            for (const auto& m : messages)
            {
                const juce::uint8 d[3] = { static_cast<juce::uint8> (m[0]), static_cast<juce::uint8> (m[1]), static_cast<juce::uint8> (m[2]) };
                buffer.addEvent (d, 3, 0);
            }
            float l[64] {}, r[64] {};
            float* outputs[2] = { l, r };
            rack.process (outputs, 2, 64, buffer);
            lastOutput = l[63];
        }

        bool heard (const std::vector<std::string>& log, std::initializer_list<const char*> expected) const
        {
            return log == std::vector<std::string> (expected.begin(), expected.end());
        }
    };
}

TEST_CASE ("Capas: el teclado dividido manda cada tecla a su instrumento, con su octava")
{
    Setup s;
    s.rack.setRange (0, 0, 59);
    s.rack.setOctave (0, 1);
    s.rack.setRange (1, 60, 127);
    s.rack.setOctave (1, -2);

    s.run ({ { 0x90, 59, 100 }, { 0x90, 60, 90 } });
    CHECK (s.heard (s.a, { "90 71 100" }));
    CHECK (s.heard (s.b, { "90 36 90" }));

    s.a.clear();
    s.b.clear();
    s.run ({ { 0x80, 59, 0 }, { 0x90, 60, 0 } });       // la segunda, con fuerza 0
    CHECK (s.heard (s.a, { "80 71 0" }));
    CHECK (s.heard (s.b, { "80 36 0" }));
}

TEST_CASE ("Capas: superpuestas suenan juntas y el pedal llega a todas")
{
    Setup s;
    s.run ({ { 0x90, 60, 100 }, { 0xb0, 64, 127 } });
    CHECK (s.heard (s.a, { "90 60 100", "b0 64 127" }));
    CHECK (s.a == s.b);
    CHECK_NEAR (s.lastOutput, 0.75f, 1.0e-4f);
    CHECK_NEAR (s.rack.consumeOutputPeak(), 0.5f, 1.0e-4f);
}

TEST_CASE ("Capas: cambiar tramo u octava con una tecla pulsada no la deja colgada")
{
    Setup s;
    s.run ({ { 0x91, 60, 100 } });
    s.a.clear();
    s.b.clear();
    s.rack.setOctave (0, 1);
    s.rack.setRange (1, 0, 40);

    // Volver a pulsar: se apaga la que sonaba y entra con los ajustes nuevos.
    s.run ({ { 0x91, 60, 80 } });
    CHECK (s.heard (s.a, { "81 60 0", "91 72 80" }));
    CHECK (s.heard (s.b, { "81 60 0" }));

    s.run ({ { 0x81, 60, 0 } });
    CHECK (s.a.back() == "81 72 0");
    CHECK (s.b.size() == 1);
    CHECK (s.rack.host (0).countHeldNotes() == 0 && s.rack.host (1).countHeldNotes() == 0);
}

TEST_CASE ("Capas: fuera del teclado no suena, silenciar corta y vaciar devuelve los ajustes de partida")
{
    Setup s;
    s.rack.setOctave (0, 4);
    s.run ({ { 0x90, 100, 100 } });
    CHECK (s.a.empty());
    CHECK (s.b.size() == 1);

    s.b.clear();
    s.rack.setMuted (1, true);
    s.run ({ { 0x90, 50, 100 } });
    CHECK (std::find (s.b.begin(), s.b.end(), "80 100 0") != s.b.end());     // el corte apaga la que sonaba
    CHECK (std::none_of (s.b.begin(), s.b.end(), [] (const std::string& m) { return m[0] == '9'; }));
    CHECK (s.rack.host (1).countHeldNotes() == 0);

    s.rack.setRange (1, 10, 20);
    s.rack.setOctave (1, 2);
    CHECK (s.rack.clearLayer (1) != nullptr);
    CHECK (s.rack.host (1).getInstrument() == nullptr);
    CHECK (s.rack.getLowKey (1) == 0 && s.rack.getHighKey (1) == 127 && s.rack.getOctave (1) == 0 && ! s.rack.isMuted (1));
}

TEST_CASE ("Capas: tocar un sonido directamente no mira el tramo ni la octava ni suena en las demás")
{
    Setup s;
    s.rack.setRange (0, 0, 10);
    s.rack.setOctave (0, 2);
    s.rack.playDirect (0, 90, 100);
    s.run ({});
    s.rack.playDirect (0, 90, 0);
    s.run ({});
    CHECK (s.heard (s.a, { "90 90 100", "80 90 0" }));
    CHECK (s.b.empty());
}
