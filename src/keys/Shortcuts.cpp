#include "keys/Shortcuts.h"

#include "i18n/I18n.h"

namespace amt::keys
{
    namespace
    {
        using K = juce::KeyPress;
        constexpr int ctrl = juce::ModifierKeys::commandModifier, shift = juce::ModifierKeys::shiftModifier, alt = juce::ModifierKeys::altModifier;
        constexpr const char* settingsKey = "shortcuts";
        constexpr const char* rootTag = "AMTSHORTCUTS";

        juce::String u (const char* text) { return juce::String::fromUTF8 (i18n::tr (text)); }
        int upper (int code) { return code >= 'a' && code <= 'z' ? code - 'a' + 'A' : code; }
        int modsOf (const K& k) { return k.getModifiers().getRawFlags() & (ctrl | shift | alt); }
        /** Un signo de puntuación: según el teclado, sale con Mayús, con AltGr o solo. */
        bool isSign (int c) { return c > ' ' && c < 127 && ! (c >= '0' && c <= '9') && ! (c >= 'A' && c <= 'Z') && ! (c >= 'a' && c <= 'z'); }

        struct Named { const char* text; int code; };
        const std::vector<Named>& namedKeys()
        {
            static const std::vector<Named> list {
                { "Space", K::spaceKey }, { "Enter", K::returnKey }, { "Home", K::homeKey }, { "End", K::endKey }, { "Del", K::deleteKey },
                { "Back", K::backspaceKey }, { "Ins", K::insertKey }, { "PgUp", K::pageUpKey }, { "PgDn", K::pageDownKey },
                { "Left", K::leftKey }, { "Right", K::rightKey }, { "Up", K::upKey }, { "Down", K::downKey }, { "Tab", K::tabKey }, { "Esc", K::escapeKey },
                { "Num0", K::numberPad0 }, { "Num1", K::numberPad1 }, { "Num2", K::numberPad2 }, { "Num3", K::numberPad3 }, { "Num4", K::numberPad4 },
                { "Num5", K::numberPad5 }, { "Num6", K::numberPad6 }, { "Num7", K::numberPad7 }, { "Num8", K::numberPad8 }, { "Num9", K::numberPad9 },
                { "Num*", K::numberPadMultiply }, { "Num/", K::numberPadDivide }, { "NumPlus", K::numberPadAdd }, { "Num-", K::numberPadSubtract },
                { "Num.", K::numberPadDecimalPoint },
                { "F1", K::F1Key }, { "F2", K::F2Key }, { "F3", K::F3Key }, { "F4", K::F4Key }, { "F5", K::F5Key }, { "F6", K::F6Key },
                { "F7", K::F7Key }, { "F8", K::F8Key }, { "F9", K::F9Key }, { "F10", K::F10Key }, { "F11", K::F11Key }, { "F12", K::F12Key },
                { "Plus", '+' }, { "Pipe", '|' }
            };
            return list;
        }

        K parseOne (juce::String text)
        {
            int mods = 0;
            for (;;)
            {
                if (text.startsWith ("Ctrl+"))       { mods |= ctrl;  text = text.substring (5); }
                else if (text.startsWith ("Shift+")) { mods |= shift; text = text.substring (6); }
                else if (text.startsWith ("Alt+"))   { mods |= alt;   text = text.substring (4); }
                else break;
            }
            for (const auto& n : namedKeys())
                if (text == n.text)
                    return K (n.code, juce::ModifierKeys (mods), 0);
            if (text.startsWithChar ('#') && text.length() > 1)
                return K (text.substring (1).getIntValue(), juce::ModifierKeys (mods), 0);
            return text.length() == 1 ? K (upper (static_cast<int> (text[0])), juce::ModifierKeys (mods), 0) : K();
        }

        Shortcuts* current = nullptr;
    }

    const Scheme& defaultScheme (Family family)
    {
        // En la mesa de DJ, las teclas que ya tenía el programa
        const auto& list = schemes (family);
        return family == Family::dj ? list.back() : list.front();
    }

    const Area* findArea (std::string_view id)
    {
        for (const auto& a : areas())
            if (id == a.id)
                return &a;
        return nullptr;
    }

    const Command* findCommand (std::string_view area, std::string_view command)
    {
        if (const auto* a = findArea (area))
            for (const auto& c : a->commands)
                if (command == c.id)
                    return &c;
        return nullptr;
    }

    Keys parse (const juce::String& text)
    {
        Keys list;
        for (const auto& part : juce::StringArray::fromTokens (text, "|", {}))
            if (const auto k = parseOne (part.trim()); k.isValid())
                list.push_back (k);
        return list;
    }

    juce::String toText (const Keys& list)
    {
        juce::StringArray parts;
        for (const auto& k : list)
        {
            if (! k.isValid())
                continue;
            juce::String s;
            if (k.getModifiers().isCommandDown()) s << "Ctrl+";
            if (k.getModifiers().isShiftDown())   s << "Shift+";
            if (k.getModifiers().isAltDown())     s << "Alt+";
            const int code = upper (k.getKeyCode());
            const auto& names = namedKeys();
            const auto found = std::find_if (names.begin(), names.end(), [code] (const auto& n) { return n.code == code; });
            if (found != names.end())           s << found->text;
            else if (code > ' ' && code < 127)  s << juce::String::charToString (static_cast<juce::juce_wchar> (code));
            else                                s << "#" << code;
            parts.add (s);
        }
        return parts.joinIntoString ("|");
    }

    bool same (const juce::KeyPress& a, const juce::KeyPress& b)
    {
        return a.isValid() && b.isValid() && upper (a.getKeyCode()) == upper (b.getKeyCode()) && modsOf (a) == modsOf (b);
    }

    juce::KeyPress normalise (const juce::KeyPress& k)
    {
        // Con AltGr, Windows dice que están Ctrl y Alt pulsadas: lo que cuenta es el signo
        const int c = static_cast<int> (k.getTextCharacter());
        const auto mods = modsOf (k);
        if (isSign (c) && k.getKeyCode() < 127 && ((mods & (ctrl | alt)) == (ctrl | alt) || (mods & (ctrl | alt)) == 0))
            return K (c);
        return K (upper (k.getKeyCode()), juce::ModifierKeys (mods), 0);
    }

    juce::String display (const juce::KeyPress& k)
    {
        if (! k.isValid())
            return {};
        juce::String s;
        if (k.getModifiers().isCommandDown()) s << "Ctrl+";
        if (k.getModifiers().isShiftDown())   s << u ("Mayús+");
        if (k.getModifiers().isAltDown())     s << "Alt+";
        const int code = upper (k.getKeyCode());
        if (code == K::spaceKey)          return s + u ("Espacio");
        if (code == K::homeKey)           return s + juce::String::fromUTF8 (i18n::trc ("tecla", "Inicio"));
        if (code == K::endKey)            return s + juce::String::fromUTF8 (i18n::trc ("tecla", "Fin"));
        if (code == K::deleteKey)         return s + u ("Supr");
        if (code == K::backspaceKey)      return s + u ("Retroceso");
        if (code == K::returnKey)         return s + juce::String::fromUTF8 (i18n::trc ("tecla", "Intro"));
        if (code == K::insertKey)         return s + u ("Insert");
        if (code == K::pageUpKey)         return s + u ("Re Pág");
        if (code == K::pageDownKey)       return s + u ("Av Pág");
        if (code == K::tabKey)            return s + "Tab";
        if (code == K::leftKey)           return s + juce::String::fromUTF8 ("←");
        if (code == K::rightKey)          return s + juce::String::fromUTF8 ("→");
        if (code == K::upKey)             return s + juce::String::fromUTF8 ("↑");
        if (code == K::downKey)           return s + juce::String::fromUTF8 ("↓");
        if (code == '-')                  return s + juce::String::fromUTF8 ("−");
        if (code > ' ' && code < 0x250)   return s + juce::String::charToString (static_cast<juce::juce_wchar> (code));
        if (code >= K::numberPad0 && code <= K::numberPad9)
            return s + "Num " + juce::String (code - K::numberPad0);
        if (code == K::numberPadMultiply)     return s + "Num *";
        if (code == K::numberPadDivide)       return s + "Num /";
        if (code == K::numberPadAdd)          return s + "Num +";
        if (code == K::numberPadSubtract)     return s + "Num -";
        if (code == K::numberPadDecimalPoint) return s + "Num .";
        return s + K (k.getKeyCode()).getTextDescription();      // F2...
    }

    // =====================================================================================
    Shortcuts::Shortcuts (juce::PropertiesFile& s)
        : settings (s), daw (&defaultScheme (Family::daw)), dj (&defaultScheme (Family::dj))
    {
        loadDefaults (Family::none, true);
        if (const auto xml = settings.getXmlValue (settingsKey))
            fromXml (*xml);
        else
            loadOldStudioKeys();
    }

    const Scheme& Shortcuts::getScheme (Family family) const { return family == Family::dj ? *dj : *daw; }

    Keys Shortcuts::defaultsFor (std::string_view area, std::string_view command) const
    {
        const auto* a = findArea (area);
        const auto* c = findCommand (area, command);
        if (c == nullptr || c->defaults.empty())
            return {};
        size_t column = 0;
        if (c->defaults.size() > 1)
        {
            const auto& list = schemes (a->family);
            for (size_t i = 0; i < list.size(); ++i)
                if (&list[i] == &getScheme (a->family))
                    column = i;
        }
        return parse (juce::String::fromUTF8 (c->defaults[std::min (column, c->defaults.size() - 1)]));
    }

    void Shortcuts::loadDefaults (Family family, bool all)
    {
        for (const auto& a : areas())
            if (all || a.family == family)
                for (const auto& c : a.commands)
                    keys[a.id][c.id] = defaultsFor (a.id, c.id);
    }

    void Shortcuts::loadOldStudioKeys()
    {
        // v0.37: solo se podían cambiar las del Estudio, sobre las que traía entonces el programa
        const auto xml = settings.getXmlValue ("studio.shortcuts");
        if (xml == nullptr)
            return;
        for (const auto& s : schemes (Family::daw))
            if (juce::String (s.id) == settings.getValue ("studio.shortcuts.scheme", "classic"))
                daw = &s;
        loadDefaults (Family::daw, false);
        for (auto* e : xml->getChildWithTagNameIterator ("KEY"))
        {
            const auto command = e->getStringAttribute ("command").toStdString();
            if (findCommand ("studio", command) == nullptr)
                continue;
            const int code = e->getIntAttribute ("code");
            const Keys own = code != 0 ? Keys { K (code, juce::ModifierKeys (e->getIntAttribute ("mods") & (ctrl | shift | alt)), 0) } : Keys {};
            takeFromOthers ("studio", command, own);
            entry ("studio", command) = own;
        }
        settings.setValue (settingsKey, toXml().get());
    }

    void Shortcuts::setScheme (Family family, const juce::String& id)
    {
        for (const auto& s : schemes (family))
            if (id == s.id)
                (family == Family::dj ? dj : daw) = &s;
        loadDefaults (family, false);
        changed();
    }

    Keys& Shortcuts::entry (std::string_view area, std::string_view command)
    {
        return keys[std::string (area)][std::string (command)];
    }

    const Keys& Shortcuts::keysFor (std::string_view area, std::string_view command) const
    {
        static const Keys none;
        const auto a = keys.find (area);
        if (a == keys.end())
            return none;
        const auto c = a->second.find (command);
        return c != a->second.end() ? c->second : none;
    }

    std::string_view Shortcuts::find (std::string_view area, const juce::KeyPress& pressed) const
    {
        const auto a = keys.find (area);
        if (a == keys.end())
            return {};
        for (const auto& [command, own] : a->second)
            for (const auto& k : own)
                if (same (k, pressed))
                    return command;
        // Los signos, por el carácter: el «+» o el «[» no están en la misma tecla en todos los teclados
        const int c = static_cast<int> (pressed.getTextCharacter());
        const int held = modsOf (pressed) & (ctrl | alt);
        if (! isSign (c) || (held != 0 && held != (ctrl | alt)))
            return {};
        for (const auto& [command, own] : a->second)
            for (const auto& k : own)
                if (modsOf (k) == 0 && k.getKeyCode() == c)
                    return command;
        return {};
    }

    bool Shortcuts::isDefault (std::string_view area, std::string_view command) const
    {
        const auto& now = keysFor (area, command);
        const auto d = defaultsFor (area, command);
        return now.size() == d.size() && std::equal (d.begin(), d.end(), now.begin(), same);
    }

    bool Shortcuts::anyChanged() const
    {
        for (const auto& a : areas())
            for (const auto& c : a.commands)
                if (! isDefault (a.id, c.id))
                    return true;
        return false;
    }

    void Shortcuts::takeFromOthers (std::string_view area, std::string_view command, const Keys& taken)
    {
        for (auto& [other, own] : keys[std::string (area)])
            if (other != command)
                std::erase_if (own, [&taken] (const auto& x) { return std::any_of (taken.begin(), taken.end(), [&x] (const auto& t) { return same (x, t); }); });
    }

    void Shortcuts::set (std::string_view area, std::string_view command, const juce::KeyPress& key, bool keepOthers)
    {
        if (findCommand (area, command) == nullptr)
            return;
        const Keys added = key.isValid() ? Keys { key } : Keys {};
        takeFromOthers (area, command, added);
        auto& own = entry (area, command);
        if (! keepOthers)
            own = added;
        else if (std::none_of (own.begin(), own.end(), [&key] (const auto& x) { return same (x, key); }))
            own.insert (own.end(), added.begin(), added.end());
        changed();
    }

    void Shortcuts::reset (std::string_view area, std::string_view command)
    {
        const auto d = defaultsFor (area, command);
        takeFromOthers (area, command, d);
        entry (area, command) = d;
        changed();
    }

    void Shortcuts::resetArea (std::string_view area)
    {
        if (const auto* a = findArea (area))
            for (const auto& c : a->commands)
                entry (area, c.id) = defaultsFor (area, c.id);
        changed();
    }

    void Shortcuts::resetAll()
    {
        loadDefaults (Family::none, true);
        changed();
    }

    juce::String Shortcuts::reserved (std::string_view area, const juce::KeyPress& k)
    {
        if (k.isKeyCode (K::escapeKey))
            return u ("Esc no se puede cambiar: quita la selección y cierra ventanas.");
        if (k.isKeyCode (K::F1Key))
            return u ("F1 es la ayuda en todo el programa.");
        if (k.isKeyCode (K::tabKey))
            return u ("Tab sirve para pasar de un mando a otro.");
        if (k.isKeyCode (K::F4Key) && k.getModifiers().isAltDown())
            return u ("Alt+F4 cierra el programa.");
        const int code = upper (k.getKeyCode());
        if (area == "score" && (modsOf (k) & (ctrl | alt)) == 0 && ((code >= 'A' && code <= 'G') || (code >= '0' && code <= '9')))
            return u ("En Partituras, las letras de la A a la G y los números escriben notas y figuras.");
        return {};
    }

    juce::String Shortcuts::text (std::string_view area, std::string_view command) const
    {
        const auto& own = keysFor (area, command);
        return own.empty() ? juce::String() : display (own.front());
    }

    juce::String Shortcuts::fill (std::string_view area, const juce::String& translated) const
    {
        auto s = translated;
        for (int from = s.indexOfChar ('{'); from >= 0; from = s.indexOfChar (from + 1, '{'))
        {
            const int to = s.indexOfChar (from, '}');
            if (to < 0)
                break;
            const auto keyText = text (area, s.substring (from + 1, to).toStdString());
            s = s.replaceSection (from, to - from + 1, keyText.isEmpty() ? u ("(sin tecla)") : keyText);
        }
        return s;
    }

    juce::String Shortcuts::withKey (const juce::String& translated, std::string_view area, std::string_view command) const
    {
        const auto* c = findCommand (area, command);
        const auto written = c != nullptr ? parse (c->written) : Keys {};
        if (written.empty())
            return translated;
        const auto before = display (written.front()), now = text (area, command);
        if (before == now)
            return translated;
        const auto bracket = "(" + before + ")";
        if (const int at = translated.lastIndexOf (bracket); at >= 0)
            return now.isEmpty() ? (translated.substring (0, at).trimEnd() + translated.substring (at + bracket.length()))
                                 : translated.replaceSection (at, bracket.length(), "(" + now + ")");
        // «... (M: en el cursor)»
        const auto open = "(" + before + ": ";
        if (const int at = translated.lastIndexOf (open); at >= 0)
            return now.isEmpty() ? translated.substring (0, at).trimEnd() : translated.replaceSection (at, open.length(), "(" + now + ": ");
        // «... (tecla T)»
        const auto last = " " + before + ")";
        if (const int at = translated.lastIndexOf (last); at >= 0)
        {
            if (now.isNotEmpty())
                return translated.replaceSection (at, last.length(), " " + now + ")");
            const int bracketAt = translated.substring (0, at).lastIndexOfChar ('(');
            return bracketAt >= 0 ? translated.substring (0, bracketAt).trimEnd() + translated.substring (at + last.length()) : translated;
        }
        // «... Atajo: Ctrl+X.»
        const auto colon = ": " + before;
        if (const int at = translated.lastIndexOf (colon); at >= 0)
            return translated.replaceSection (at, colon.length(), ": " + (now.isEmpty() ? u ("ninguno") : now));
        return translated;
    }

    // =====================================================================================
    std::unique_ptr<juce::XmlElement> Shortcuts::toXml() const
    {
        auto xml = std::make_unique<juce::XmlElement> (rootTag);
        xml->setAttribute ("version", 1);
        xml->setAttribute ("daw", daw->id);
        xml->setAttribute ("dj", dj->id);
        for (const auto& a : areas())
            for (const auto& c : a.commands)
                if (! isDefault (a.id, c.id))
                {
                    auto* e = xml->createNewChildElement ("KEY");
                    e->setAttribute ("area", a.id);
                    e->setAttribute ("command", c.id);
                    e->setAttribute ("keys", toText (keysFor (a.id, c.id)));
                }
        return xml;
    }

    juce::String Shortcuts::fromXml (const juce::XmlElement& xml)
    {
        if (! xml.hasTagName (rootTag))
            return u ("No es un archivo de atajos de AudioMasterTool.");
        if (xml.getIntAttribute ("version") > 1)
            return u ("Esos atajos se guardaron con una versión más nueva del programa.");
        const auto choose = [&xml] (const char* attribute, Family family) -> const Scheme*
        {
            for (const auto& s : schemes (family))
                if (xml.getStringAttribute (attribute) == s.id)
                    return &s;
            return &defaultScheme (family);
        };
        daw = choose ("daw", Family::daw);
        dj = choose ("dj", Family::dj);
        loadDefaults (Family::none, true);
        for (auto* e : xml.getChildWithTagNameIterator ("KEY"))
        {
            const auto area = e->getStringAttribute ("area").toStdString(), command = e->getStringAttribute ("command").toStdString();
            if (findCommand (area, command) == nullptr)
                continue;           // de una versión posterior
            auto own = parse (e->getStringAttribute ("keys"));
            std::erase_if (own, [&area] (const auto& k) { return reserved (area, k).isNotEmpty(); });
            // Una versión nueva puede traer de serie, en otra orden, una tecla que aquí se había puesto a esta
            takeFromOthers (area, command, own);
            entry (area, command) = own;
        }
        changed();
        return {};
    }

    juce::File Shortcuts::folder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Atajos");
    }

    juce::String Shortcuts::saveTo (const juce::File& file) const
    {
        if (! file.getParentDirectory().createDirectory() || ! toXml()->writeTo (file))
            return u ("No se puede escribir el archivo: ") + file.getFullPathName();
        return {};
    }

    juce::String Shortcuts::loadFrom (const juce::File& file)
    {
        if (file.getSize() > 1024 * 1024)
            return u ("No es un archivo de atajos de AudioMasterTool.");
        const auto xml = juce::XmlDocument::parse (file);
        return xml != nullptr ? fromXml (*xml) : u ("No es un archivo de atajos de AudioMasterTool.");
    }

    void Shortcuts::changed()
    {
        settings.setValue (settingsKey, toXml().get());
        sendSynchronousChangeMessage();
    }

    // =====================================================================================
    Shortcuts& shortcuts()
    {
        jassert (current != nullptr);
        return *current;
    }
    void setShortcuts (Shortcuts* instance) { current = instance; }

    Watcher::~Watcher()
    {
        if (callback && current != nullptr)
            current->removeChangeListener (this);
    }

    void Watcher::watch (std::function<void()> onChange)
    {
        callback = std::move (onChange);
        shortcuts().addChangeListener (this);
        callback();
    }
}
