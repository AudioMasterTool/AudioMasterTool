// Los mandos (controladores MIDI) que trae un SFZ.
#include "TestFramework.h"
#include "instruments/Instrument.h"
#include "studio/StudioEngine.h"

#include <cmath>

using namespace amt;

namespace
{
    // Mudo mientras CC21 valga 0; CC1 sin nombre; el 64 es el pedal y no es un mando
    const char* const text =
        "<control>\n"
        "label_cc21=Micro cercano\n"
        "label_cc300=Sala\n"
        "set_cc300=127\n"
        "label_cc64=Pedal\n"
        "label_cc50=No hace nada\n"
        "<global> ampeg_release=0.01\n"
        "<region> sample=*sine key=60 volume=-6 amplitude_oncc21=100 volume_oncc1=-12\n"
        "<region> sample=*sine key=62 amplitude_oncc300=100 locc64=0 hicc64=127\n";

    struct Sfz
    {
        juce::File dir = juce::File::createTempFile ("amt-mandos");
        juce::File file = dir.getChildFile ("con mandos.sfz");
        Sfz() { dir.createDirectory(); file.replaceWithText (text, false, false, "\n"); }
        ~Sfz() { dir.deleteRecursively(); }

        std::unique_ptr<instruments::Instrument> load() const
        {
            juce::String error;
            auto i = instruments::createSfzInstrument (file, error);
            if (i != nullptr)
                i->prepare (48000.0, 512);
            return i;
        }
    };

    float play (instruments::Instrument& instrument, int note, std::initializer_list<juce::MidiMessage> before = {})
    {
        juce::AudioBuffer<float> out (2, 512);
        juce::MidiBuffer midi;
        for (const auto& m : before)
            midi.addEvent (m, 0);
        instrument.process (out, midi);
        midi.clear();
        midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
        float peak = 0.0f;
        for (int i = 0; i < 40; ++i)
        {
            instrument.process (out, midi);
            midi.clear();
            peak = i > 10 ? std::max (peak, out.getMagnitude (0, 512)) : peak;
        }
        midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        for (int i = 0; i < 20; ++i)
        {
            instrument.process (out, midi);
            midi.clear();
        }
        return peak;
    }
}

TEST_CASE ("SFZ: sus controladores salen como mandos, con su nombre y su valor de partida")
{
    const Sfz sfz;
    const auto i = sfz.load();
    REQUIRE (i != nullptr);
    const auto& p = i->parameters();
    REQUIRE (p.size() == 3);                                    // ni el pedal ni el que no se usa
    CHECK (juce::String::fromUTF8 (p[0].name) == "Micro cercano" && std::string (p[0].id) == "cc21");
    CHECK (juce::String::fromUTF8 (p[1].name) == "Sala" && std::abs (p[1].defaultValue - 1.0f) < 0.01f);
    CHECK (std::string (p[2].id) == "cc1");
    CHECK (i->parameterIndex ("cc300") == 1 && i->parameterIndex ("cc64") == -1);
}

TEST_CASE ("SFZ: mover un mando hace sonar un instrumento que estaba mudo")
{
    const Sfz sfz;
    const auto i = sfz.load();
    REQUIRE (i != nullptr);
    CHECK (play (*i, 60) < 1.0e-4f);
    CHECK (play (*i, 62) > 0.05f);                              // el de Sala parte abierto
    i->setParameter (0, 1.0f);
    const float full = play (*i, 60);
    CHECK (full > 0.05f);
    i->setParameter (0, 0.5f);
    CHECK (std::abs (play (*i, 60) / full - 0.5f) < 0.05f);
    // Fuera de rango o un mando que no existe
    i->setParameter (0, 7.0f);
    CHECK (std::abs (i->getParameter (0) - 1.0f) < 1.0e-6f);
    i->setParameter (99, 1.0f);
    i->setParameter (-1, 1.0f);
    // Un controlador MIDI manda igual, y «reponer controladores» vuelve a lo elegido
    CHECK (play (*i, 60, { juce::MidiMessage::controllerEvent (1, 21, 0) }) < 1.0e-4f);
    CHECK (std::abs (play (*i, 60, { juce::MidiMessage::allControllersOff (1) }) / full - 1.0f) < 0.05f);
}

TEST_CASE ("SFZ: los mandos cambiados se guardan y se recuperan")
{
    const Sfz sfz;
    const auto a = sfz.load(), b = sfz.load();
    REQUIRE (a != nullptr && b != nullptr);
    CHECK (a->saveState().getSize() == 0);
    a->setParameter (0, 0.75f);
    const auto state = a->saveState();
    CHECK (state.toString() == "cc21=0.75000;");
    b->setParameter (2, 0.9f);
    b->restoreState (state);
    CHECK (std::abs (b->getParameter (0) - 0.75f) < 1.0e-4f);
    CHECK (b->getParameter (2) < 1.0e-6f);
    CHECK (std::abs (play (*b, 60) - play (*a, 60)) < 1.0e-3f);
    b->restoreState (juce::MemoryBlock ("basura;cc21=;=3;cc999=1", 23));      // no rompe nada
}

TEST_CASE ("SFZ en el Estudio: los mandos se automatizan, se deshacen y se guardan con la canción")
{
    const Sfz sfz;
    const auto loader = [&sfz] (const studio::InstrumentRef&, double, int, std::function<void (std::unique_ptr<instruments::Instrument>, const juce::String&)> done)
    { done (sfz.load(), {}); };
    const auto folder = sfz.dir.getChildFile ("Cancion");
    const studio::AutomationId id { studio::AutomationTarget::instrument, 0, "cc21" };
    {
        studio::StudioEngine e;
        e.prepare (48000.0, 512, 0, 0);
        e.setInstrumentLoader (loader);
        REQUIRE (e.newProject (folder).isEmpty());
        const int t = e.addTrack ("sfz", studio::TrackSource::midi, 0, false);
        studio::InstrumentRef ref;
        ref.kind = "sfz";
        ref.location = sfz.file.getFullPathName();
        ref.name = "con mandos";
        e.setTrackInstrument (t, sfz.load(), ref, false);
        const auto info = e.describeAutomation (t, id);
        REQUIRE (info.has_value());
        CHECK (info->name.contains ("Micro cercano"));
        e.beginControlGesture (t, id);
        e.moveControl (t, id, 0.6f);
        e.endControlGesture (t, id);
        CHECK (std::abs (e.getControlValue (t, id) - 0.6f) < 1.0e-5f);
        e.undo();
        CHECK (e.getControlValue (t, id) < 1.0e-5f);
        e.redo();
        CHECK (std::abs (e.getControlValue (t, id) - 0.6f) < 1.0e-5f);
        REQUIRE (e.saveProject().isEmpty());
    }
    studio::StudioEngine again;
    again.prepare (48000.0, 512, 0, 0);
    again.setInstrumentLoader (loader);
    REQUIRE (again.openProject (folder).isEmpty());
    CHECK (std::abs (again.getControlValue (again.getNumTracks() - 1, id) - 0.6f) < 1.0e-4f);
}
