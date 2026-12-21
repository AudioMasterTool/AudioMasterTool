// Seguimiento de notas del InstrumentHost: ninguna nota se queda colgada.
#include "TestFramework.h"
#include "instruments/InstrumentHost.h"

#include <array>
#include <cstdio>
#include <string>
#include <vector>

using namespace amt::instruments;

namespace
{
    /** Instrumento falso que apunta los mensajes que recibe. */
    struct Recorder final : Instrument
    {
        std::vector<std::string>& log;
        int& silences;
        Recorder (std::vector<std::string>& l, int& s) : log (l), silences (s) {}
        Kind kind() const noexcept override { return Kind::builtin; }
        juce::String name() const override { return "grabador"; }
        void prepare (double, int) override {}
        void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
        {
            out.clear();
            for (const auto m : midi)
            {
                char b[32];
                std::snprintf (b, sizeof b, "%02x %d %d", m.data[0], m.numBytes > 1 ? m.data[1] : 0, m.numBytes > 2 ? m.data[2] : 0);
                log.push_back (b);
            }
        }
        void allSoundOff() noexcept override { ++silences; }
    };

    void run (InstrumentHost& host, std::initializer_list<std::array<int, 3>> messages)
    {
        juce::MidiBuffer buffer;
        for (const auto& m : messages)
        {
            const juce::uint8 d[3] = { static_cast<juce::uint8> (m[0]), static_cast<juce::uint8> (m[1]), static_cast<juce::uint8> (m[2]) };
            buffer.addEvent (d, 3, 0);
        }
        float l[64] {}, r[64] {};
        float* outputs[2] = { l, r };
        host.process (outputs, 2, 64, buffer);
    }
}

TEST_CASE ("InstrumentHost: una nota repetida sin soltar se apaga antes de volver a sonar")
{
    std::vector<std::string> log;
    int silences = 0;
    InstrumentHost host;
    host.prepare (48000.0, 64);
    host.setInstrument (std::make_unique<Recorder> (log, silences)).reset();
    run (host, {});
    CHECK (silences == 1);      // preparar corta lo que sonara
    log.clear();

    run (host, { { 0x90, 60, 100 }, { 0x90, 60, 90 } });
    REQUIRE (log.size() == 3);
    CHECK (log[0] == "90 60 100" && log[1] == "80 60 0" && log[2] == "90 60 90");
    CHECK (host.countHeldNotes() == 1);
    log.clear();

    run (host, { { 0x90, 60, 0 } });        // nota con velocidad 0 = soltar
    CHECK (host.countHeldNotes() == 0 && log.size() == 1);
    log.clear();

    run (host, { { 0x80, 50, 0 } });        // un apagado que no consta pasa igual
    CHECK (log.size() == 1 && log[0] == "80 50 0");
}

TEST_CASE ("InstrumentHost: el pánico apaga nota a nota y suelta el pedal en todos los canales")
{
    std::vector<std::string> log;
    int silences = 0;
    InstrumentHost host;
    host.prepare (48000.0, 64);
    host.setInstrument (std::make_unique<Recorder> (log, silences)).reset();
    run (host, { { 0x90, 64, 100 }, { 0x91, 67, 100 }, { 0xb0, 64, 127 } });
    CHECK (host.countHeldNotes() == 2);
    log.clear();
    const int before = silences;

    host.panic();
    run (host, {});
    CHECK (silences == before + 1);
    bool off64 = false, off67 = false;
    int pedals = 0, allOff = 0;
    for (const auto& s : log)
    {
        off64 = off64 || s == "80 64 0";
        off67 = off67 || s == "81 67 0";
        pedals += (s[0] == 'b' && s.find (" 64 0") != std::string::npos) ? 1 : 0;
        allOff += s.find (" 123 0") != std::string::npos ? 1 : 0;
    }
    CHECK (off64 && off67 && pedals == 16 && allOff == 16);
    CHECK (host.countHeldNotes() == 0);
}

TEST_CASE ("InstrumentHost: el instrumento nuevo no hereda las notas del anterior")
{
    std::vector<std::string> log, log2;
    int silences = 0, silences2 = 0;
    InstrumentHost host;
    host.prepare (48000.0, 64);
    host.setInstrument (std::make_unique<Recorder> (log, silences)).reset();
    run (host, { { 0x90, 70, 100 } });
    CHECK (host.countHeldNotes() == 1);
    host.setInstrument (std::make_unique<Recorder> (log2, silences2)).reset();
    run (host, { { 0x90, 70, 100 } });
    REQUIRE (log2.size() == 1);
    CHECK (log2[0] == "90 70 100");         // sin un apagado inventado delante
    run (host, { { 0xb0, 123, 0 } });       // «todo apagado» limpia el canal
    CHECK (host.countHeldNotes() == 0);
}
