#include "dj/DjMidiMap.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <map>
#include <utility>

namespace amt::dj
{
    namespace
    {
        struct Info { Control control; const char* key; const char* name; bool deck; bool continuous; };

        const std::vector<Info>& infos()
        {
            static const std::vector<Info> list {
                { Control::play, "play", "Reproducir / pausa", true, false },
                { Control::cue, "cue", "CUE", true, false },
                { Control::sync, "sync", "SYNC", true, false },
                { Control::keyLock, "keylock", "Bloqueo de tono (KEY)", true, false },
                { Control::pfl, "pfl", "Auriculares (CUE del canal)", true, false },
                { Control::load, "load", "Cargar la canción elegida", true, false },
                { Control::fader, "fader", "Fader del canal", true, true },
                { Control::trim, "trim", "Ganancia", true, true },
                { Control::eqHigh, "eqhigh", "Agudos", true, true },
                { Control::eqMid, "eqmid", "Medios", true, true },
                { Control::eqLow, "eqlow", "Graves", true, true },
                { Control::filter, "filter", "Filtro", true, true },
                { Control::pitch, "pitch", "Fader de tempo", true, true },
                { Control::hotCue1, "hotcue1", "Memoria 1", true, false },
                { Control::hotCue2, "hotcue2", "Memoria 2", true, false },
                { Control::hotCue3, "hotcue3", "Memoria 3", true, false },
                { Control::hotCue4, "hotcue4", "Memoria 4", true, false },
                { Control::loop1, "loop1", "Bucle de 1 pulso", true, false },
                { Control::loop2, "loop2", "Bucle de 2 pulsos", true, false },
                { Control::loop4, "loop4", "Bucle de 4 pulsos", true, false },
                { Control::loop8, "loop8", "Bucle de 8 pulsos", true, false },
                { Control::loopOff, "loopoff", "Quitar el bucle", true, false },
                { Control::nudgeDown, "nudgedown", "Empujón: frenar", true, false },
                { Control::nudgeUp, "nudgeup", "Empujón: acelerar", true, false },
                { Control::crossfader, "crossfader", "Crossfader", false, true },
                { Control::master, "master", "Volumen del máster", false, true },
                { Control::cueMix, "cuemix", "Auriculares: CUE / máster", false, true },
                { Control::cueVolume, "cuevolume", "Volumen de los auriculares", false, true },
                { Control::record, "record", "Grabar la sesión", false, false },
                { Control::browse, "browse", "Recorrer la lista de canciones", false, true },
                { Control::loopHalve, "loophalve", "Bucle a la mitad", true, false },
                { Control::loopDouble, "loopdouble", "Bucle al doble", true, false },
                { Control::fxAmount, "fxamount", "Cantidad de efecto", true, true },
                { Control::fxSelect, "fxselect", "Cambiar de efecto", true, false },
                { Control::jog, "jog", "Plato (jog): girar", true, true },
                { Control::jogTouch, "jogtouch", "Plato (jog): tocar el disco", true, false },
                { Control::brake, "brake", "Floritura: freno", true, false },
                { Control::spinback, "spinback", "Floritura: rebobinar", true, false },
                { Control::echoOut, "echoout", "Floritura: eco de salida", true, false },
                { Control::roll, "roll", "Floritura: redoble", true, false },
                { Control::sweep, "sweep", "Floritura: barrido de filtro", true, false },
                { Control::buildUp, "buildup", "Floritura: subida", true, false },
                { Control::autoMix, "automix", "Mezcla automática", false, false },
                { Control::hotCue5, "hotcue5", "Memoria 5", true, false },
                { Control::hotCue6, "hotcue6", "Memoria 6", true, false },
                { Control::hotCue7, "hotcue7", "Memoria 7", true, false },
                { Control::hotCue8, "hotcue8", "Memoria 8", true, false },
                { Control::pad1, "pad1", "Pad 1 (según el modo de los pads)", true, false },
                { Control::pad2, "pad2", "Pad 2 (según el modo de los pads)", true, false },
                { Control::pad3, "pad3", "Pad 3 (según el modo de los pads)", true, false },
                { Control::pad4, "pad4", "Pad 4 (según el modo de los pads)", true, false },
                { Control::pad5, "pad5", "Pad 5 (según el modo de los pads)", true, false },
                { Control::pad6, "pad6", "Pad 6 (según el modo de los pads)", true, false },
                { Control::pad7, "pad7", "Pad 7 (según el modo de los pads)", true, false },
                { Control::pad8, "pad8", "Pad 8 (según el modo de los pads)", true, false },
                { Control::padMode, "padmode", "Pads: siguiente modo", true, false },
                { Control::loopIn, "loopin", "Bucle: marcar el inicio (IN)", true, false },
                { Control::loopOut, "loopout", "Bucle: marcar el final (OUT)", true, false },
                { Control::reloop, "reloop", "Bucle: salir o volver a él (RELOOP)", true, false },
                { Control::beatJumpBack, "beatjumpback", "Salto de pulsos hacia atrás", true, false },
                { Control::beatJumpForward, "beatjumpforward", "Salto de pulsos hacia delante", true, false },
                { Control::slip, "slip", "Deslizamiento (SLIP)", true, false },
                { Control::reverse, "reverse", "Marcha atrás", true, false },
                { Control::censor, "censor", "Censura: marcha atrás mientras se mantiene", true, false },
                { Control::tempoMaster, "tempomaster", "Plato maestro del tempo", true, false },
                { Control::quantize, "quantize", "Cuantizar (Q)", false, false },
                { Control::stemVocals, "stemvocals", "Pista: voz", true, false },
                { Control::stemDrums, "stemdrums", "Pista: batería", true, false },
                { Control::stemBass, "stembass", "Pista: bajo", true, false },
                { Control::stemOther, "stemother", "Pista: otros", true, false },
                { Control::fx1On, "fx1on", "Efectos 1: encender", false, false },
                { Control::fx2On, "fx2on", "Efectos 2: encender", false, false },
                { Control::fx1Amount, "fx1amount", "Efectos 1: cantidad", false, true },
                { Control::fx2Amount, "fx2amount", "Efectos 2: cantidad", false, true },
                { Control::fx1Select, "fx1select", "Efectos 1: cambiar de efecto", false, false },
                { Control::fx2Select, "fx2select", "Efectos 2: cambiar de efecto", false, false },
                { Control::micOn, "micon", "Micrófono", false, false },
                { Control::preview, "preview", "Preescuchar la canción elegida", false, false },
                { Control::prepare, "prepare", "Añadir a «Preparar»", false, false },
            };
            return list;
        }

        const Info& infoFor (Control c)
        {
            for (const auto& i : infos())
                if (i.control == c)
                    return i;
            return infos().front();
        }

        int parseNumber (const juce::String& text)
        {
            const auto t = text.trim();
            if (t.startsWithIgnoreCase ("0x"))
                return t.substring (2).getHexValue32();
            return t.getIntValue();
        }
    }

    bool isDeckControl (Control c) noexcept  { return infoFor (c).deck; }
    bool isContinuous (Control c) noexcept   { return infoFor (c).continuous; }
    const char* controlName (Control c) noexcept { return infoFor (c).name; }
    const char* controlKey (Control c) noexcept  { return infoFor (c).key; }

    bool controlFromCommand (std::string_view command, Control& control, int& deck)
    {
        const bool ofDeck = command.size() > 2 && command[1] == '.';
        deck = ofDeck && command[0] >= 'a' && command[0] <= 'd' ? command[0] - 'a' : 0;
        const auto name = ofDeck ? command.substr (2) : command;
        for (const auto& i : infos())
            if (i.deck == ofDeck && juce::String (i.key).equalsIgnoreCase (juce::String (name.data(), name.size())))
            {
                control = i.control;
                return true;
            }
        return false;
    }

    // =====================================================================================
    bool Binding::matches (int status, int data1) const noexcept
    {
        int t = status & 0xF0;
        if (t == 0x80)
            t = 0x90;     // nota soltada = la misma tecla
        return t == type && (status & 0x0F) == channel && (t == 0xE0 || data1 == number);
    }

    juce::String Binding::describe() const
    {
        const auto message = type == 0xE0 ? juce::String::fromUTF8 (amt::i18n::tr ("Rueda de tono"))
                           : (type == 0x90 ? juce::String::fromUTF8 (amt::i18n::tr ("Nota ")) : juce::String ("CC ")) + juce::String (number);
        return message + juce::String::fromUTF8 (amt::i18n::tr (" · canal ")) + juce::String (channel + 1)
               + (relative ? juce::String::fromUTF8 (amt::i18n::tr (" · relativo")) : juce::String())
               + (fine ? juce::String::fromUTF8 (amt::i18n::tr (" · 14 bits")) : juce::String())
               + (invert ? juce::String::fromUTF8 (amt::i18n::tr (" · invertido")) : juce::String());
    }

    void MidiMap::add (const Binding& b)
    {
        // Un mensaje maneja un solo mando, y un mando de un plato tiene una sola asignación
        list.erase (std::remove_if (list.begin(), list.end(), [&b] (const Binding& o)
        {
            return (o.type == b.type && o.channel == b.channel && o.number == b.number)
                   || (o.control == b.control && o.deck == b.deck);
        }), list.end());
        list.push_back (b);
    }

    void MidiMap::remove (Control c, int deck)
    {
        list.erase (std::remove_if (list.begin(), list.end(), [c, deck] (const Binding& o) { return o.control == c && o.deck == deck; }),
                    list.end());
    }

    const Binding* MidiMap::find (Control c, int deck) const
    {
        for (const auto& b : list)
            if (b.control == c && b.deck == deck)
                return &b;
        return nullptr;
    }

    const Binding* MidiMap::findFor (int status, int data1) const noexcept
    {
        for (const auto& b : list)
            if (b.matches (status, data1))
                return &b;
        return nullptr;
    }

    float MidiMap::valueOf (const Binding& b, int high, int low) noexcept
    {
        const float v = static_cast<float> (high << 7 | low) / 16383.0f;
        return b.invert ? 1.0f - v : v;
    }

    std::optional<Action> MidiMap::translate (const juce::uint8* data, int size) const
    {
        if (data == nullptr || size < 2)
            return std::nullopt;
        const int status = data[0], d1 = data[1] & 0x7F, d2 = size > 2 ? data[2] & 0x7F : 0;
        const int type = status & 0xF0;
        if (type != 0x80 && type != 0x90 && type != 0xB0 && type != 0xE0)
            return std::nullopt;
        const int channel = status & 0x0F;
        const int before = type == 0xB0 ? std::exchange (lastControl, channel * 128 + d1) : lastControl;
        const auto absolute = [] (const Binding* b) { return b != nullptr && isContinuous (b->control) && ! b->relative; };
        if (type == 0xB0 && d1 >= 32 && d1 < 64 && findFor (status, d1) == nullptr)
        {
            // La parte fina de un mando de 14 bits
            const auto* b = findFor (status, d1 - 32);
            if (! absolute (b))
                return std::nullopt;
            auto& pair = pairs[static_cast<std::size_t> (channel * 32 + d1 - 32)];
            pair.streak = static_cast<juce::uint8> (before == channel * 128 + d1 - 32 ? std::min (pair.streak + 1, sureAfter) : 0);
            pair.low = static_cast<juce::uint8> (d2);
            if (! b->fine && pair.streak < sureAfter)
                return std::nullopt;
            return Action { b->control, b->deck, valueOf (*b, pair.high, pair.low), false, false };
        }
        if (const auto* found = findFor (status, d1))
        {
            const auto& b = *found;
            Action a;
            a.control = b.control;
            a.deck = b.deck;
            const bool down = type == 0x90 ? d2 > 0 : (type == 0xB0 ? d2 >= 64 : false);
            if (b.relative)
            {
                // Codificador: 1..63 = +pasos, 65..127 = -pasos (complemento a dos de 7 bits)
                a.relative = true;
                a.value = static_cast<float> (d2 < 64 ? d2 : d2 - 128);
                return a;
            }
            if (type == 0xE0)
            {
                if (! isContinuous (b.control))
                    return std::nullopt;
                a.value = valueOf (b, d2, d1);
                return a;
            }
            if (isContinuous (b.control) && type == 0xB0)
            {
                if (d1 < 32)
                {
                    auto& pair = pairs[static_cast<std::size_t> (channel * 32 + d1)];
                    const int previous = std::exchange (pair.high, static_cast<juce::uint8> (d2));
                    if (b.fine || pair.streak >= sureAfter)
                    {
                        // La fina viene detrás: mientras, lo más cerca de donde estaba, para que no dé un salto
                        if (d2 != previous)
                            pair.low = d2 > previous ? 0 : 127;
                        a.value = valueOf (b, d2, pair.low);
                        return a;
                    }
                }
                float v = static_cast<float> (d2) / 127.0f;
                a.value = b.invert ? 1.0f - v : v;
                return a;
            }
            a.pressed = b.invert ? ! down : down;
            a.value = a.pressed ? 1.0f : 0.0f;
            return a;
        }
        return std::nullopt;
    }

    std::unique_ptr<juce::XmlElement> MidiMap::toXml() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("DJMIDI");
        xml->setAttribute ("device", deviceName);
        for (const auto& b : list)
        {
            auto* e = xml->createNewChildElement ("BIND");
            e->setAttribute ("control", controlKey (b.control));
            e->setAttribute ("deck", b.deck);
            e->setAttribute ("type", b.type);
            e->setAttribute ("channel", b.channel);
            e->setAttribute ("number", b.number);
            e->setAttribute ("invert", b.invert);
            e->setAttribute ("relative", b.relative);
            if (b.fine)
                e->setAttribute ("fine", true);
        }
        return xml;
    }

    MidiMap MidiMap::fromXml (const juce::XmlElement& xml)
    {
        MidiMap m;
        m.deviceName = xml.getStringAttribute ("device");
        for (auto* e : xml.getChildWithTagNameIterator ("BIND"))
        {
            const auto key = e->getStringAttribute ("control");
            for (const auto& i : infos())
                if (key == i.key)
                {
                    Binding b;
                    b.control = i.control;
                    b.deck = juce::jlimit (0, 3, e->getIntAttribute ("deck"));
                    b.type = e->getIntAttribute ("type");
                    if (b.type != 0x90 && b.type != 0xE0)
                        b.type = 0xB0;
                    b.channel = juce::jlimit (0, 15, e->getIntAttribute ("channel"));
                    b.number = juce::jlimit (0, 127, e->getIntAttribute ("number"));
                    b.invert = e->getBoolAttribute ("invert");
                    b.relative = e->getBoolAttribute ("relative");
                    b.fine = b.type == 0xB0 && b.number < 32 && e->getBoolAttribute ("fine");
                    m.add (b);
                }
        }
        return m;
    }

    MidiMap MidiMap::fromMixxx (const juce::XmlElement& xml, int* imported, int* skipped, juce::String* name)
    {
        MidiMap m;
        int ok = 0, skip = 0;
        if (name != nullptr)
            if (auto* info = xml.getChildByName ("info"))
                if (auto* n = info->getChildByName ("name"))
                    *name = n->getAllSubText().trim();

        // Claves de Mixxx que tienen equivalente directo
        static const std::map<juce::String, Control> deckKeys {
            { "play", Control::play }, { "cue_default", Control::cue }, { "cue_gotoandplay", Control::cue },
            { "beatsync", Control::sync }, { "sync_enabled", Control::sync }, { "keylock", Control::keyLock },
            { "pfl", Control::pfl }, { "LoadSelectedTrack", Control::load }, { "volume", Control::fader },
            { "pregain", Control::trim }, { "rate", Control::pitch },
            { "hotcue_1_activate", Control::hotCue1 }, { "hotcue_2_activate", Control::hotCue2 },
            { "hotcue_3_activate", Control::hotCue3 }, { "hotcue_4_activate", Control::hotCue4 },
            { "beatloop_1_toggle", Control::loop1 }, { "beatloop_2_toggle", Control::loop2 },
            { "beatloop_4_toggle", Control::loop4 }, { "beatloop_8_toggle", Control::loop8 },
            { "beatloop_1_activate", Control::loop1 }, { "beatloop_2_activate", Control::loop2 },
            { "beatloop_4_activate", Control::loop4 }, { "beatloop_8_activate", Control::loop8 },
            { "reloop_toggle", Control::reloop }, { "reloop_exit", Control::loopOff },
            { "rate_temp_down", Control::nudgeDown }, { "rate_temp_up", Control::nudgeUp },
            { "loop_halve", Control::loopHalve }, { "loop_double", Control::loopDouble },
            { "jog", Control::jog },
            { "hotcue_5_activate", Control::hotCue5 }, { "hotcue_6_activate", Control::hotCue6 },
            { "hotcue_7_activate", Control::hotCue7 }, { "hotcue_8_activate", Control::hotCue8 },
            { "loop_in", Control::loopIn }, { "loop_out", Control::loopOut },
            { "beatjump_backward", Control::beatJumpBack }, { "beatjump_forward", Control::beatJumpForward },
            { "slip_enabled", Control::slip }, { "reverse", Control::reverse }, { "reverseroll", Control::censor },
            { "sync_leader", Control::tempoMaster },
        };
        static const std::map<juce::String, Control> masterKeys {
            { "crossfader", Control::crossfader }, { "gain", Control::master }, { "volume", Control::master },
            { "headMix", Control::cueMix }, { "headGain", Control::cueVolume },
        };

        auto deckOf = [] (const juce::String& group) -> int
        {
            // [Channel1] a [Channel4] → platos A a D
            for (int ch = 1; ch <= 4; ++ch)
                if (group.contains ("[Channel" + juce::String (ch) + "]"))
                    return ch - 1;
            return -1;
        };

        const auto* controller = xml.getChildByName ("controller");
        const auto* controls = controller != nullptr ? controller->getChildByName ("controls") : nullptr;
        if (controls == nullptr)
            controls = xml.getChildByName ("controls");
        if (controls != nullptr)
        {
            for (auto* c : controls->getChildWithTagNameIterator ("control"))
            {
                const auto group = c->getChildElementAllSubText ("group", {}).trim();
                const auto key = c->getChildElementAllSubText ("key", {}).trim();
                const int status = parseNumber (c->getChildElementAllSubText ("status", "0"));
                const int number = parseNumber (c->getChildElementAllSubText ("midino", "0"));
                const auto* options = c->getChildByName ("options");
                const bool script = options != nullptr && options->getChildByName ("script-binding") != nullptr;
                const int type = status & 0xF0;
                if (type == 0x80)
                    continue;       // nota soltada: va con la pulsada
                std::optional<Control> control;
                int deck = 0;
                if (! script)
                {
                    if (const int d = deckOf (group); d >= 0)
                    {
                        deck = d;
                        if (group.startsWith ("[EqualizerRack1_"))
                        {
                            if (key == "parameter1") control = Control::eqLow;
                            if (key == "parameter2") control = Control::eqMid;
                            if (key == "parameter3") control = Control::eqHigh;
                        }
                        else if (group.startsWith ("[QuickEffectRack1_") && key == "super1")
                        {
                            control = Control::filter;
                        }
                        else if (group.startsWith ("[Channel"))
                        {
                            if (const auto it = deckKeys.find (key); it != deckKeys.end())
                                control = it->second;
                        }
                    }
                    else if (group == "[Master]" || group == "[Mixer]")
                    {
                        if (const auto it = masterKeys.find (key); it != masterKeys.end())
                            control = it->second;
                    }
                    else if ((group == "[Library]" && key == "MoveVertical") || (group == "[Playlist]" && key == "SelectTrackKnob"))
                    {
                        control = Control::browse;
                    }
                }
                if (! control.has_value() || (type != 0x90 && type != 0xB0 && type != 0xE0) || number < 0 || number > 127)
                {
                    ++skip;
                    continue;
                }
                // Sin SHIFT: si dos mensajes llevan al mismo mando, se queda el primero
                if (m.find (*control, deck) != nullptr)
                {
                    ++skip;
                    continue;
                }
                Binding b;
                b.control = *control;
                b.deck = deck;
                b.type = type;
                b.channel = status & 0x0F;
                b.number = number;
                b.invert = options != nullptr && options->getChildByName ("invert") != nullptr;
                b.relative = options != nullptr && (options->getChildByName ("selectknob") != nullptr || options->getChildByName ("relative") != nullptr);
                if (*control == Control::browse || *control == Control::jog)
                    b.relative = true;
                if (type == 0xE0)
                    b.number = 0;
                if (type == 0xB0 && ! b.relative && options != nullptr)
                {
                    // Los dos mensajes de un mando de 14 bits son una sola asignación, la del CC de abajo
                    if (options->getChildByName ("fourteen-bit-lsb") != nullptr && number >= 32 && number < 64)
                    {
                        b.number = number - 32;
                        b.fine = true;
                    }
                    else if (options->getChildByName ("fourteen-bit-msb") != nullptr && number < 32)
                        b.fine = true;
                }
                m.add (b);
                ++ok;
            }
        }
        if (imported != nullptr) *imported = ok;
        if (skipped != nullptr) *skipped = skip;
        return m;
    }

    std::optional<Binding> learnFrom (const juce::uint8* data, int size, Control c, int deck)
    {
        if (data == nullptr || size < 2)
            return std::nullopt;
        const int type = data[0] & 0xF0;
        // Para aprender vale una nota pulsada o un CC (no una nota soltada)
        if (! ((type == 0x90 && size > 2 && data[2] > 0) || type == 0xB0 || (type == 0xE0 && isContinuous (c))))
            return std::nullopt;
        Binding b;
        b.control = c;
        b.deck = isDeckControl (c) ? juce::jlimit (0, 3, deck) : 0;
        b.type = type;
        b.channel = data[0] & 0x0F;
        b.number = type == 0xE0 ? 0 : data[1] & 0x7F;
        b.relative = c == Control::browse || c == Control::jog;
        return b;
    }
}
