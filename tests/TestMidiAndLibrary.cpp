#include "TestFramework.h"
#include "library/LibraryIndex.h"
#include "midi/MidiEventQueue.h"

#include <thread>

using namespace amt;

// --- Cola MIDI ----------------------------------------------------------------

TEST_CASE ("MIDI: la cola entrega en orden y vacia")
{
    midi::MidiEventQueue q (8);
    CHECK (q.capacity() == 8);

    for (std::uint8_t n = 60; n < 65; ++n)
        CHECK (q.push ({ { 0x90, n, 100 }, 3, 1 }));

    std::vector<int> notes;
    const auto count = q.popAll ([&] (const midi::MidiEvent& e) { notes.push_back (e.data[1]); });
    CHECK (count == 5);
    CHECK ((notes == std::vector<int> { 60, 61, 62, 63, 64 }));
    CHECK (q.popAll ([] (const midi::MidiEvent&) {}) == 0);
}

TEST_CASE ("MIDI: la cola llena descarta y cuenta")
{
    midi::MidiEventQueue q (5);   // se redondea a 8
    CHECK (q.capacity() == 8);
    int accepted = 0;
    for (int i = 0; i < 12; ++i)
        accepted += q.push ({ { 0x90, 60, 1 }, 3, 0 }) ? 1 : 0;
    CHECK (accepted == 8);
    CHECK (q.droppedCount() == 4);

    q.clear();
    CHECK (q.push ({ { 0x80, 60, 0 }, 3, 0 }));
    CHECK (q.popAll ([] (const midi::MidiEvent&) {}) == 1);
}

TEST_CASE ("MIDI: varios productores y un consumidor")
{
    midi::MidiEventQueue q (1 << 16);
    constexpr int perThread = 5000;

    std::thread a ([&] { for (int i = 0; i < perThread; ++i) q.push ({ { 0x90, 1, 0 }, 3, 1 }); });
    std::thread b ([&] { for (int i = 0; i < perThread; ++i) q.push ({ { 0x90, 2, 0 }, 3, 2 }); });

    int fromA = 0, fromB = 0, total = 0;
    while (total < 2 * perThread)
    {
        total += static_cast<int> (q.popAll ([&] (const midi::MidiEvent& e)
        {
            fromA += e.source == 1 ? 1 : 0;
            fromB += e.source == 2 ? 1 : 0;
        }));
    }
    a.join();
    b.join();
    CHECK (fromA == perThread);
    CHECK (fromB == perThread);
    CHECK (q.droppedCount() == 0);
}

TEST_CASE ("MIDI: longitud de mensajes cortos")
{
    CHECK (midi::shortMessageLength (0x90) == 3);
    CHECK (midi::shortMessageLength (0xC5) == 2);
    CHECK (midi::shortMessageLength (0xE0) == 3);
    CHECK (midi::shortMessageLength (0xF8) == 1);
    CHECK (midi::shortMessageLength (0xF0) == 0);
    CHECK (midi::shortMessageLength (0x40) == 0);
}

// --- Biblioteca -----------------------------------------------------------------

TEST_CASE ("Biblioteca: nombres y extensiones")
{
    CHECK (library::sampleKindForExtension (".SFZ") == library::EntryKind::sfz);
    CHECK (library::sampleKindForExtension (".sf2") == library::EntryKind::sf2);
    CHECK (! library::sampleKindForExtension (".wav").has_value());

    CHECK (library::displayNameFromFileName ("Salamander_Grand__Piano.sfz") == "Salamander Grand Piano");
    CHECK (library::displayNameFromFileName (".sfz") == ".sfz");
    CHECK (library::normaliseForSearch ("Él Pianó ÑANDÚ") == "el piano nandu");

    CHECK (library::isPlayable (library::EntryKind::sf2));
    CHECK (! library::isPlayable (library::EntryKind::pluginEffect));
}

TEST_CASE ("Biblioteca: orden, duplicados, favoritos y busqueda")
{
    using library::EntryKind;
    library::LibraryIndex index;

    index.replaceKinds ({ EntryKind::sfz, EntryKind::sf2 }, {
        { EntryKind::sfz, "Violín", "C:/m/violin.sfz", "Cuerdas", "", false },
        { EntryKind::sf2, "General MIDI", "C:/m/gm.sf2", "SoundFonts", "", false },
        { EntryKind::sfz, "Piano de cola", "C:/m/piano.sfz", "Pianos", "", false },
        { EntryKind::sfz, "Piano de cola", "C:/m/piano.sfz", "Pianos", "", false },   // duplicado
    });
    index.add ({ EntryKind::pluginEffect, "Reverb", "vst3:reverb", "Acme", "Fx", false });

    CHECK (index.entries().size() == 4);
    CHECK (index.entries()[0].name == "General MIDI");
    CHECK (index.count (EntryKind::sfz) == 2);

    CHECK (index.setFavourite (EntryKind::sfz, "C:/m/violin.sfz", true));
    CHECK (index.entries()[0].location == "C:/m/violin.sfz");

    library::Filter f;
    f.text = "VIOLIN cuerdas";
    auto r = index.search (f);
    CHECK (r.size() == 1);

    f = {};
    f.onlyPlayable = true;
    CHECK (index.search (f).size() == 3);

    f = {};
    f.kind = EntryKind::sfz;
    f.text = "piano";
    CHECK (index.search (f).size() == 1);

    f = {};
    f.onlyFavourites = true;
    CHECK (index.search (f).size() == 1);

    // Al volver a escanear se conserva el favorito y desaparece lo que ya no existe.
    index.replaceKinds ({ EntryKind::sfz }, { { EntryKind::sfz, "Violín", "C:/m/violin.sfz", "Cuerdas", "", false } });
    CHECK (index.count (EntryKind::sfz) == 1);
    CHECK (index.find (EntryKind::sfz, "C:/m/violin.sfz")->favourite);
    CHECK (index.find (EntryKind::sfz, "C:/m/piano.sfz") == nullptr);
    CHECK (index.find (EntryKind::sf2, "C:/m/gm.sf2") != nullptr);

    CHECK (index.remove (EntryKind::pluginEffect, "vst3:reverb"));
    CHECK (! index.remove (EntryKind::pluginEffect, "vst3:reverb"));
}
