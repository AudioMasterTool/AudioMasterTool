// Atajos de teclado: los juegos de cada programa, los cambios, el archivo para llevárselos y los de versiones anteriores.
#include "TestFramework.h"
#include "dj/DjMidiMap.h"
#include "keys/Shortcuts.h"

#include <set>

using namespace amt;
using keys::Family;
using K = juce::KeyPress;
using M = juce::ModifierKeys;

namespace
{
    struct Fixture
    {
        juce::TemporaryFile file { ".settings" };
        juce::PropertiesFile settings { file.getFile(), {} };
    };

    K ctrl (int code)  { return K (code, M::ctrlModifier, 0); }
}

TEST_CASE ("atajos: cada programa tiene sus teclas, sin repetirlas dentro de una herramienta")
{
    Fixture f;
    keys::Shortcuts s (f.settings);
    for (const auto family : { Family::daw, Family::dj })
        for (const auto& scheme : keys::schemes (family))
        {
            s.setScheme (family, scheme.id);
            CHECK (juce::String (s.getScheme (family).id) == scheme.id);
            for (const auto& area : keys::areas())
            {
                std::set<juce::String> used;
                for (const auto& c : area.commands)
                {
                    for (const auto& k : s.keysFor (area.id, c.id))
                    {
                        const auto text = keys::toText ({ k });
                        const bool fresh = used.insert (text).second;
                        if (! fresh)
                            std::printf ("    %s / %s: %s repetida en %s\n", scheme.id, area.id, text.toRawUTF8(), c.id);
                        CHECK (fresh);
                        CHECK (s.find (area.id, k) == c.id);
                        CHECK (keys::Shortcuts::reserved (area.id, k).isEmpty());
                    }
                }
            }
        }
}

TEST_CASE ("atajos: los nombres de orden no se repiten y las tablas están completas")
{
    for (const auto& area : keys::areas())
    {
        const auto columns = area.family == Family::none ? size_t { 1 } : keys::schemes (area.family).size();
        std::set<std::string> ids;
        for (const auto& c : area.commands)
        {
            CHECK (ids.insert (c.id).second);
            CHECK (c.defaults.size() == 1 || c.defaults.size() == columns);
            for (const auto* text : c.defaults)
            {
                // Lo que se escribe en las tablas se entiende entero
                const auto wanted = juce::StringArray::fromTokens (juce::String::fromUTF8 (text), "|", {});
                CHECK (keys::parse (juce::String::fromUTF8 (text)).size() == static_cast<size_t> (juce::String (text).isEmpty() ? 0 : wanted.size()));
            }
        }
    }
}

TEST_CASE ("atajos: se escriben y se leen igual")
{
    const keys::Keys all { ctrl ('Z'), K ('Z', M::ctrlModifier | M::shiftModifier, 0), K (K::spaceKey), K (K::deleteKey), K (K::numberPadMultiply),
                           K (K::F9Key, M::altModifier, 0), K (K::pageDownKey, M::ctrlModifier, 0) };
    const auto back = keys::parse (keys::toText (all));
    CHECK (back.size() == all.size());
    for (size_t i = 0; i < std::min (back.size(), all.size()); ++i)
        CHECK (keys::same (all[i], back[i]));
    CHECK (keys::parse ("Ctrl+NoExiste").empty());
}

TEST_CASE ("atajos: al poner una tecla se le quita a quien la tenía, y se guarda")
{
    Fixture f;
    {
        keys::Shortcuts s (f.settings);
        s.setScheme (Family::daw, "classic");
        CHECK (s.find ("studio", K ('S')) == "split");
        s.set ("studio", "mute", K ('S'));
        CHECK (s.find ("studio", K ('S')) == "mute");
        CHECK (s.keysFor ("studio", "split").empty());
        CHECK (! s.isDefault ("studio", "split"));
        CHECK (s.anyChanged());
        s.set ("practice", "play", K ('P'), true);
        CHECK (s.keysFor ("practice", "play").size() == 2);
        // Otra herramienta puede usar la misma tecla
        CHECK (s.find ("practice", K (K::spaceKey)) == "play");
        CHECK (s.find ("studio", K (K::spaceKey)) == "play");
    }
    keys::Shortcuts again (f.settings);
    CHECK (juce::String (again.getScheme (Family::daw).id) == "classic");
    CHECK (again.find ("studio", K ('S')) == "mute");
    CHECK (again.keysFor ("practice", "play").size() == 2);
    again.reset ("studio", "split");
    CHECK (again.find ("studio", K ('S')) == "split");
    again.resetAll();
    CHECK (! again.anyChanged());
}

TEST_CASE ("atajos: cambiar de programa quita los cambios de sus herramientas y respeta las demás")
{
    Fixture f;
    keys::Shortcuts s (f.settings);
    s.set ("studio", "split", K ('Q'));
    s.set ("practice", "loop", K ('Q'));
    s.setScheme (Family::daw, "protools");
    CHECK (s.find ("studio", ctrl ('E')) == "split");
    CHECK (s.find ("practice", K ('Q')) == "loop");
}

TEST_CASE ("atajos: el archivo lleva todo a otro ordenador, y uno que no vale no cambia nada")
{
    Fixture a, b;
    keys::Shortcuts one (a.settings), two (b.settings);
    one.setScheme (Family::daw, "reaper");
    one.setScheme (Family::dj, "rekordbox");
    one.set ("studio", "split", K ('Q'));
    juce::TemporaryFile out (keys::Shortcuts::extension);
    CHECK (one.saveTo (out.getFile()).isEmpty());
    CHECK (two.loadFrom (out.getFile()).isEmpty());
    CHECK (juce::String (two.getScheme (Family::daw).id) == "reaper");
    CHECK (juce::String (two.getScheme (Family::dj).id) == "rekordbox");
    CHECK (two.find ("studio", K ('Q')) == "split");

    juce::TemporaryFile bad (".amtatajos");
    bad.getFile().replaceWithText ("<OTRACOSA/>");
    CHECK (two.loadFrom (bad.getFile()).isNotEmpty());
    CHECK (two.find ("studio", K ('Q')) == "split");
}

TEST_CASE ("atajos: se conservan los que se cambiaron en la versión 0.37")
{
    Fixture f;
    juce::XmlElement old ("SHORTCUTS");
    auto* k = old.createNewChildElement ("KEY");
    k->setAttribute ("command", "split");
    k->setAttribute ("code", 'Q');
    k->setAttribute ("mods", static_cast<int> (M::ctrlModifier));
    f.settings.setValue ("studio.shortcuts", &old);
    keys::Shortcuts s (f.settings);
    CHECK (juce::String (s.getScheme (Family::daw).id) == "classic");
    CHECK (s.find ("studio", ctrl ('Q')) == "split");
    CHECK (s.find ("studio", K ('R')) == "record");
}

TEST_CASE ("atajos: los textos enseñan la tecla de ahora")
{
    Fixture f;
    keys::Shortcuts s (f.settings);
    s.setScheme (Family::daw, "classic");
    const auto u = [] (const char* t) { return juce::String::fromUTF8 (t); };
    CHECK (s.withKey (u ("Grabar en las pistas armadas (R)"), "studio", "record") == u ("Grabar en las pistas armadas (R)"));
    s.set ("studio", "record", K ('G'));
    CHECK (s.withKey (u ("Grabar en las pistas armadas (R)"), "studio", "record") == u ("Grabar en las pistas armadas (G)"));
    s.set ("studio", "record", {});
    CHECK (s.withKey (u ("Grabar en las pistas armadas (R)"), "studio", "record") == u ("Grabar en las pistas armadas"));
    CHECK (s.withKey (u ("Pulsa al ritmo (tecla T)"), "metronome", "tap") == u ("Pulsa al ritmo (tecla T)"));
    s.set ("metronome", "tap", K ('B'));
    CHECK (s.withKey (u ("Pulsa al ritmo (tecla T)"), "metronome", "tap") == u ("Pulsa al ritmo (tecla B)"));
    s.set ("practice", "loop", K ('B'));
    CHECK (s.fill ("practice", u ("{loop}: bucle")) == "B: bucle");
}

TEST_CASE ("atajos: cada orden de la mesa de DJ mueve un mando que existe")
{
    for (const auto& c : keys::findArea ("dj")->commands)
    {
        if (std::string_view (c.id) == "search")
            continue;
        dj::Control control {};
        int deck = -1;
        CHECK (dj::controlFromCommand (c.id, control, deck));
        CHECK (! dj::isContinuous (control));
        const std::string_view id (c.id);
        CHECK (deck == (id.size() > 2 && id[1] == '.' ? id[0] - 'a' : 0));
    }
    dj::Control control {};
    int deck = 0;
    CHECK (! dj::controlFromCommand ("play", control, deck));
    CHECK (! dj::controlFromCommand ("a.record", control, deck));
}

TEST_CASE ("MIDI de la mesa de DJ: los cuatro platos se guardan y se leen")
{
    dj::MidiMap map;
    map.deviceName = "Prueba";
    for (int d = 0; d < 4; ++d)
        map.add ({ dj::Control::pad8, d, 0x90, d, 40, false, false });
    map.add ({ dj::Control::fx2Amount, 0, 0xB0, 4, 7, false, false });
    const auto xml = map.toXml();
    REQUIRE (xml != nullptr);
    const auto back = dj::MidiMap::fromXml (*xml);
    CHECK (back.bindings() == map.bindings());
    const juce::uint8 press[3] = { 0x93, 40, 127 };
    const auto action = back.translate (press, 3);
    REQUIRE (action.has_value());
    CHECK (action->deck == 3 && action->control == dj::Control::pad8 && action->pressed);
}
