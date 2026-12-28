#include "modules/studio/Shortcuts.h"

#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <algorithm>

namespace amt::modules
{
    namespace
    {
        constexpr const char* settingsKey = "studio.shortcuts";
        constexpr const char* schemeKey = "studio.shortcuts.scheme";

        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        using Keys = std::vector<juce::KeyPress>;
        constexpr int ctrl = juce::ModifierKeys::commandModifier, shift = juce::ModifierKeys::shiftModifier, alt = juce::ModifierKeys::altModifier;
        juce::KeyPress key (int code, int modifiers = 0) { return { code, juce::ModifierKeys (modifiers), 0 }; }

        int upper (int code) { return code >= 'a' && code <= 'z' ? code - 'a' + 'A' : code; }

        /** La misma tecla con los mismos Ctrl, Mayús y Alt (sin mirar mayúsculas ni el carácter que escribe). */
        bool same (const juce::KeyPress& a, const juce::KeyPress& b)
        {
            const auto mods = [] (const juce::KeyPress& k) { return k.getModifiers().getRawFlags() & (ctrl | shift | alt); };
            return a.isValid() && b.isValid() && upper (a.getKeyCode()) == upper (b.getKeyCode()) && mods (a) == mods (b);
        }

        size_t indexOf (StudioCommand command)
        {
            const auto& list = StudioShortcuts::all();
            for (size_t i = 0; i < list.size(); ++i)
                if (list[i].command == command)
                    return i;
            jassertfalse;
            return 0;
        }
    }

    const std::vector<StudioShortcuts::Info>& StudioShortcuts::all()
    {
        using C = StudioCommand;
        using K = juce::KeyPress;
        // orden, nombre en los ajustes, nombre, grupo; teclas de siempre, como Studio One, como Pro Tools
        static const std::vector<Info> list {
            { C::play, "play", "Reproducir / parar", "Transporte",
              { key (K::spaceKey) }, { key (K::spaceKey) }, { key (K::spaceKey) } },
            { C::record, "record", "Grabar", "Transporte",
              { key ('R') }, { key (K::numberPadMultiply), key (K::spaceKey, ctrl) }, { key (K::F12Key), key (K::spaceKey, ctrl), key (K::numberPad3) } },
            { C::toStart, "start", "Ir al principio", "Transporte",
              { key (K::homeKey) }, { key (','), key (K::homeKey) }, { key (K::returnKey), key (K::homeKey) } },
            { C::loop, "loop", "Activar o desactivar el bucle", "Transporte",
              { key ('L') }, { key (K::numberPadDivide), key ('L') }, { key ('L', ctrl | shift), key (K::numberPad4) } },
            { C::loopSelection, "loop.selection", "Bucle en lo seleccionado", "Transporte",
              {}, { key ('P', shift), key ('P') }, {} },
            { C::click, "click", "Activar o desactivar el metrónomo", "Transporte",
              {}, { key ('C') }, { key (K::numberPad7) } },
            { C::tapTempo, "tap", "Marcar el tempo a golpes", "Transporte",
              { key ('T') }, { key ('T', shift) }, { key ('T', shift) } },
            { C::capture, "capture", "Capturar lo tocado sin grabar", "Transporte",
              { key ('R', shift) }, { key ('R', shift) }, { key ('R', ctrl | shift) } },
            { C::marker, "marker", "Poner un marcador", "Transporte",
              { key ('M') }, { key (K::insertKey), key ('Y') }, { key (K::returnKey, shift) } },
            { C::nextMarker, "marker.next", "Ir al marcador siguiente", "Transporte",
              { key (K::rightKey, alt) }, { key ('N', shift), key (K::rightKey, alt) }, { key (K::rightKey, alt) } },
            { C::previousMarker, "marker.prev", "Ir al marcador anterior", "Transporte",
              { key (K::leftKey, alt) }, { key ('B', shift), key (K::leftKey, alt) }, { key (K::leftKey, alt) } },
            { C::toolArrow, "tool.arrow", "Herramienta: flecha", "Edición",
              { key ('1') }, { key ('1') }, { key ('1'), key (K::F8Key) } },
            { C::toolRange, "tool.range", "Herramienta: tramo", "Edición",
              { key ('2') }, { key ('2') }, { key ('2'), key (K::F7Key) } },
            { C::toolSplit, "tool.split", "Herramienta: tijera", "Edición",
              { key ('3') }, { key ('3') }, { key ('3') } },
            { C::toolErase, "tool.erase", "Herramienta: goma", "Edición",
              { key ('4') }, { key ('4') }, { key ('4') } },
            { C::toolPaint, "tool.paint", "Herramienta: lápiz", "Edición",
              { key ('5') }, { key ('5') }, { key ('5'), key (K::F10Key) } },
            { C::snap, "snap", "Ajustar a la rejilla", "Edición",
              { key ('N') }, { key ('N') }, { key ('N') } },
            { C::undo, "undo", "Deshacer", "Edición",
              { key ('Z', ctrl) }, { key ('Z', ctrl) }, { key ('Z', ctrl) } },
            { C::redo, "redo", "Rehacer", "Edición",
              { key ('Y', ctrl), key ('Z', ctrl | shift) }, { key ('Y', ctrl), key ('Z', ctrl | shift) }, { key ('Z', ctrl | shift), key ('Y', ctrl) } },
            { C::cut, "cut", "Cortar", "Edición",
              { key ('X', ctrl) }, { key ('X', ctrl) }, { key ('X', ctrl) } },
            { C::copy, "copy", "Copiar", "Edición",
              { key ('C', ctrl) }, { key ('C', ctrl) }, { key ('C', ctrl) } },
            { C::paste, "paste", "Pegar", "Edición",
              { key ('V', ctrl) }, { key ('V', ctrl) }, { key ('V', ctrl) } },
            { C::duplicate, "duplicate", "Duplicar", "Edición",
              { key ('D', ctrl) }, { key ('D'), key ('D', ctrl) }, { key ('D', ctrl) } },
            { C::remove, "delete", "Borrar", "Edición",
              { key (K::deleteKey), key (K::backspaceKey) }, { key (K::deleteKey), key (K::backspaceKey) }, { key (K::deleteKey), key (K::backspaceKey) } },
            { C::split, "split", "Dividir en el cursor", "Edición",
              { key ('S') }, { key ('X', alt) }, { key ('E', ctrl), key ('B') } },
            { C::selectAll, "select.all", "Seleccionar todo", "Edición",
              { key ('A', ctrl) }, { key ('A', ctrl) }, { key ('A', ctrl) } },
            { C::selectTrack, "select.track", "Seleccionar toda la pista", "Edición",
              { key ('A', ctrl | shift) }, { key ('A', ctrl | shift) }, { key ('A', ctrl | shift) } },
            { C::addTrack, "track.add", "Añadir una pista", "Pista",
              {}, { key ('T') }, { key ('N', ctrl | shift) } },
            { C::mute, "mute", "Silenciar la pista", "Pista",
              {}, { key ('M') }, { key ('M', shift) } },
            { C::solo, "solo", "Pista en solo", "Pista",
              {}, { key ('S') }, { key ('S', shift) } },
            { C::arm, "arm", "Armar la pista para grabar", "Pista",
              {}, { key ('R') }, { key ('R', shift) } },
            { C::monitor, "monitor", "Escuchar la entrada de la pista", "Pista",
              {}, { key ('U') }, { key ('I', shift) } },
            { C::automation, "automation", "Ver la automatización de la pista", "Pista",
              {}, { key ('A') }, { key ('-') } },
            { C::taller, "taller", "Pista más alta", "Pista",
              { key (K::downKey, ctrl) }, { key (K::downKey, ctrl) }, { key (K::downKey, ctrl) } },
            { C::shorter, "shorter", "Pista más baja", "Pista",
              { key (K::upKey, ctrl) }, { key (K::upKey, ctrl) }, { key (K::upKey, ctrl) } },
            { C::write, "write", "Escribir automatización", "Mezcla",
              { key ('W') }, { key ('K') }, {} },
            { C::meters, "meters", "Medidores del máster", "Mezcla",
              {}, {}, {} },
            { C::masterMix, "master.mix", "Masterizar la mezcla", "Mezcla",
              {}, {}, {} },
            { C::masterTrack, "master.track", "Masterizar la pista", "Mezcla",
              {}, {}, {} },
            { C::mono, "mono", "Escuchar en mono", "Mezcla",
              {}, {}, {} },
            { C::dim, "dim", "Atenuar la escucha", "Mezcla",
              {}, {}, {} },
            { C::showEditor, "view.editor", "Editor de notas", "Vista",
              { key (K::F2Key) }, { key (K::F2Key) }, { key (K::F2Key) } },
            { C::showMixer, "view.mixer", "Mezclador", "Vista",
              { key (K::F3Key) }, { key (K::F3Key) }, { key ('=', ctrl), key (K::F3Key) } },
            { C::showEffects, "view.effects", "Pedalera de la pista", "Vista",
              { key (K::F11Key) }, { key (K::F11Key) }, { key (K::F11Key) } },
            { C::showBrowser, "view.browser", "Explorador", "Vista",
              { key (K::F5Key) }, { key (K::F5Key) }, { key (';', alt), key (K::F5Key) } },
            { C::browseInstruments, "browse.instruments", "Explorador: instrumentos", "Vista",
              { key (K::F6Key) }, { key (K::F6Key) }, { key (K::F6Key) } },
            { C::browseEffects, "browse.effects", "Explorador: efectos", "Vista",
              { key (K::F7Key) }, { key (K::F7Key) }, {} },
            { C::browseLoops, "browse.loops", "Explorador: ritmos", "Vista",
              { key (K::F8Key) }, { key (K::F8Key) }, {} },
            { C::browseFiles, "browse.files", "Explorador: archivos", "Vista",
              { key (K::F9Key) }, { key (K::F9Key) }, { key (K::F9Key) } },
            { C::zoomIn, "zoom.in", "Acercar", "Vista",
              {}, { key ('E') }, { key ('T'), key (']', ctrl) } },
            { C::zoomOut, "zoom.out", "Alejar", "Vista",
              {}, { key ('W') }, { key ('R'), key ('[', ctrl) } },
            { C::zoomFull, "zoom.full", "Ver la canción entera", "Vista",
              { key ('Z', alt) }, { key ('Z', alt) }, { key ('A', alt) } },
            { C::zoomSelection, "zoom.selection", "Acercar a lo seleccionado", "Vista",
              { key ('S', shift) }, { key ('S', shift) }, { key ('F', alt) } },
            { C::newProject, "new", "Proyecto nuevo", "Proyecto",
              { key ('N', ctrl) }, { key ('N', ctrl) }, { key ('N', ctrl) } },
            { C::openProject, "open", "Abrir un proyecto", "Proyecto",
              { key ('O', ctrl) }, { key ('O', ctrl) }, { key ('O', ctrl) } },
            { C::save, "save", "Guardar", "Proyecto",
              { key ('S', ctrl) }, { key ('S', ctrl) }, { key ('S', ctrl) } },
            { C::saveAs, "save.as", "Guardar como", "Proyecto",
              { key ('S', ctrl | shift) }, { key ('S', ctrl | shift) }, { key ('S', ctrl | shift) } },
            { C::importFile, "import", "Importar audio o MIDI", "Proyecto",
              { key ('I', ctrl | shift) }, { key ('O', ctrl | shift) }, { key ('I', ctrl | shift) } },
            { C::exportMix, "export", "Exportar la mezcla", "Proyecto",
              { key ('E', ctrl) }, { key ('E', ctrl) }, { key ('B', ctrl | alt) } },
        };
        return list;
    }

    const StudioShortcuts::Info& StudioShortcuts::info (StudioCommand command) { return all()[indexOf (command)]; }

    StudioShortcuts::StudioShortcuts (juce::PropertiesFile& s) : settings (s) { load(); }

    const std::vector<juce::KeyPress>& StudioShortcuts::defaultsFor (const Info& i) const noexcept
    {
        return scheme == Scheme::studioOne ? i.studioOne : scheme == Scheme::proTools ? i.proTools : i.classic;
    }

    void StudioShortcuts::setScheme (Scheme newScheme)
    {
        scheme = newScheme;
        settings.setValue (schemeKey, scheme == Scheme::studioOne ? "studioone" : scheme == Scheme::proTools ? "protools" : "classic");
        resetAll();
    }

    void StudioShortcuts::load()
    {
        const auto saved = settings.getValue (schemeKey);
        scheme = saved == "protools" ? Scheme::proTools : saved == "classic" ? Scheme::classic : Scheme::studioOne;
        keys.clear();
        for (const auto& i : all())
            keys.push_back (defaultsFor (i));
        const auto xml = settings.getXmlValue (settingsKey);
        if (xml == nullptr)
            return;
        for (auto* e : xml->getChildWithTagNameIterator ("KEY"))
            for (size_t i = 0; i < all().size(); ++i)
                if (e->getStringAttribute ("command") == all()[i].id)
                {
                    const juce::KeyPress k (e->getIntAttribute ("code"), juce::ModifierKeys (e->getIntAttribute ("mods") & (ctrl | shift | alt)), 0);
                    keys[i] = e->getIntAttribute ("code") != 0 ? Keys { k } : Keys {};
                    // Una versión nueva puede traer de serie, en otra orden, una tecla que aquí se había puesto a esta
                    for (size_t other = 0; other < keys.size(); ++other)
                        if (other != i)
                            std::erase_if (keys[other], [&k] (const juce::KeyPress& x) { return same (x, k); });
                }
    }

    void StudioShortcuts::save()
    {
        juce::XmlElement xml ("SHORTCUTS");
        for (size_t i = 0; i < all().size(); ++i)
            if (! isDefault (all()[i].command))
            {
                auto* e = xml.createNewChildElement ("KEY");
                e->setAttribute ("command", all()[i].id);
                e->setAttribute ("code", keys[i].empty() ? 0 : keys[i].front().getKeyCode());
                e->setAttribute ("mods", keys[i].empty() ? 0 : keys[i].front().getModifiers().getRawFlags() & (ctrl | shift | alt));
            }
        if (xml.getNumChildElements() == 0)
            settings.removeValue (settingsKey);
        else
            settings.setValue (settingsKey, &xml);
        if (onChange)
            onChange();
    }

    StudioCommand StudioShortcuts::find (const juce::KeyPress& k) const
    {
        for (size_t i = 0; i < keys.size(); ++i)
            for (const auto& own : keys[i])
                if (same (own, k))
                    return all()[i].command;
        return StudioCommand::none;
    }

    const std::vector<juce::KeyPress>& StudioShortcuts::keysFor (StudioCommand command) const { return keys[indexOf (command)]; }

    bool StudioShortcuts::isDefault (StudioCommand command) const
    {
        const auto i = indexOf (command);
        const auto& d = defaultsFor (all()[i]);
        return keys[i].size() == d.size() && std::equal (d.begin(), d.end(), keys[i].begin(), same);
    }

    void StudioShortcuts::set (StudioCommand command, const juce::KeyPress& k)
    {
        for (auto& list : keys)
            std::erase_if (list, [&k] (const juce::KeyPress& x) { return same (x, k); });
        keys[indexOf (command)] = k.isValid() ? Keys { k } : Keys {};
        save();
    }

    void StudioShortcuts::reset (StudioCommand command)
    {
        const auto i = indexOf (command);
        for (const auto& d : defaultsFor (all()[i]))
            for (size_t other = 0; other < keys.size(); ++other)
                if (other != i)
                    std::erase_if (keys[other], [&d] (const juce::KeyPress& x) { return same (x, d); });
        keys[i] = defaultsFor (all()[i]);
        save();
    }

    void StudioShortcuts::resetAll()
    {
        for (size_t i = 0; i < keys.size(); ++i)
            keys[i] = defaultsFor (all()[i]);
        save();
    }

    juce::String StudioShortcuts::reserved (const juce::KeyPress& k)
    {
        if (k.isKeyCode (juce::KeyPress::escapeKey))
            return u ("Esc no se puede cambiar: quita la selección y cierra ventanas.");
        if (k.isKeyCode (juce::KeyPress::F1Key))
            return u ("F1 es la ayuda en todo el programa.");
        if (k.isKeyCode (juce::KeyPress::tabKey))
            return u ("Tab sirve para pasar de un mando a otro.");
        if (k.isKeyCode (juce::KeyPress::F4Key) && k.getModifiers().isAltDown())
            return u ("Alt+F4 cierra el programa.");
        return {};
    }

    juce::String StudioShortcuts::text (const juce::KeyPress& k)
    {
        if (! k.isValid())
            return {};
        using K = juce::KeyPress;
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
        if (code == K::leftKey)           return s + juce::String::fromUTF8 ("←");
        if (code == K::rightKey)          return s + juce::String::fromUTF8 ("→");
        if (code == K::upKey)             return s + juce::String::fromUTF8 ("↑");
        if (code == K::downKey)           return s + juce::String::fromUTF8 ("↓");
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

    juce::String StudioShortcuts::text (StudioCommand command) const
    {
        const auto& own = keysFor (command);
        return own.empty() ? juce::String() : text (own.front());
    }

    juce::String StudioShortcuts::withKey (const juce::String& translated, StudioCommand command) const
    {
        const auto& written = info (command).classic;
        if (written.empty())
            return translated;
        const auto before = text (written.front()), now = text (command);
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
        // «... Atajo: Ctrl+X.»
        const auto colon = ": " + before;
        if (const int at = translated.lastIndexOf (colon); at >= 0)
            return translated.replaceSection (at, colon.length(), ": " + (now.isEmpty() ? u ("ninguno") : now));
        return translated;
    }

    // =====================================================================================
    class ShortcutsPanel::Row final : public juce::Component
    {
    public:
        explicit Row (ShortcutsPanel& p) : panel (p)
        {
            change.onClick = [this] { panel.startLearning (panel.learning == index ? -1 : index); };
            clear.setButtonText (u ("Quitar"));
            clear.setTooltip (u ("Dejar esta orden sin tecla"));
            clear.onClick = [this]
            {
                panel.shortcuts.set (StudioShortcuts::all()[static_cast<size_t> (index)].command, {});
                panel.refresh();
            };
            reset.setButtonText (u ("De serie"));
            reset.setTooltip (u ("Volver a la tecla de serie"));
            reset.onClick = [this]
            {
                panel.shortcuts.reset (StudioShortcuts::all()[static_cast<size_t> (index)].command);
                panel.refresh();
            };
            for (auto* b : { &change, &clear, &reset })
            {
                b->setWantsKeyboardFocus (false);
                b->setMouseClickGrabsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            change.setTooltip (u ("Pulsa aquí y después la tecla nueva"));
            setInterceptsMouseClicks (false, true);
        }

        void show (int row)
        {
            index = row;
            const auto& info = StudioShortcuts::all()[static_cast<size_t> (row)];
            const bool waiting = panel.learning == row;
            juce::StringArray names;
            for (const auto& k : panel.shortcuts.keysFor (info.command))
                names.add (StudioShortcuts::text (k));
            change.setButtonText (waiting ? u ("Pulsa la tecla...") : names.isEmpty() ? u ("Sin tecla") : names.joinIntoString (u (" o ")));
            change.setToggleState (waiting, juce::dontSendNotification);
            clear.setEnabled (! names.isEmpty());
            reset.setEnabled (! panel.shortcuts.isDefault (info.command));
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto& list = StudioShortcuts::all();
            const auto& info = list[static_cast<size_t> (index)];
            auto area = getLocalBounds();
            if (index % 2 == 0)
            {
                g.setColour (ui::Colours::panel.withAlpha (0.6f));
                g.fillRect (area);
            }
            area.removeFromLeft (10);
            g.setFont (ui::makeFont (12.0f));
            g.setColour (ui::Colours::brass);
            const auto group = area.removeFromLeft (96);
            if (index == 0 || juce::String::fromUTF8 (list[static_cast<size_t> (index - 1)].group) != juce::String::fromUTF8 (info.group))
                g.drawText (u (info.group), group, juce::Justification::centredLeft);
            g.setFont (ui::makeFont (14.5f));
            g.setColour (ui::Colours::text);
            g.drawFittedText (u (info.name), area.withTrimmedRight (buttonsWidth), juce::Justification::centredLeft, 1, 0.8f);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (0, 4).removeFromRight (buttonsWidth);
            reset.setBounds (area.removeFromRight (92).reduced (2, 0));
            clear.setBounds (area.removeFromRight (80).reduced (2, 0));
            change.setBounds (area.reduced (2, 0));
        }

    private:
        static constexpr int buttonsWidth = 360;
        ShortcutsPanel& panel;
        int index = 0;
        juce::TextButton change, clear, reset;
    };

    ShortcutsPanel::ShortcutsPanel (StudioShortcuts& s) : shortcuts (s)
    {
        intro.setText (u ("Teclas del Estudio. Pulsa en una y después la combinación nueva; si la usa otra orden, se la quita."), juce::dontSendNotification);
        intro.setFont (ui::makeFont (14.0f));
        intro.setColour (juce::Label::textColourId, ui::Colours::textDim);
        intro.setMinimumHorizontalScale (0.8f);
        status.setFont (ui::makeFont (14.0f, true));
        status.setColour (juce::Label::textColourId, ui::Colours::amber);
        status.setMinimumHorizontalScale (0.75f);
        list.setModel (this);
        list.setRowHeight (36);
        list.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
        list.setWantsKeyboardFocus (false);
        resetAllButton.setButtonText (u ("Todas de serie"));
        resetAllButton.setTooltip (u ("Volver a las teclas de serie en todas las órdenes"));
        resetAllButton.setWantsKeyboardFocus (false);
        resetAllButton.onClick = [this]
        {
            learning = -1;
            shortcuts.resetAll();
            refresh (u ("Todas las teclas vuelven a ser las de serie."));
        };
        ui::styleCaption (schemeCaption, u ("TECLAS COMO EN"));
        schemeBox.addItem ("Studio One", 1);
        schemeBox.addItem ("Pro Tools", 2);
        schemeBox.addItem (u ("AudioMasterTool (hasta la v0.37)"), 3);
        schemeBox.setSelectedId (static_cast<int> (shortcuts.getScheme()) + 1, juce::dontSendNotification);
        schemeBox.setWantsKeyboardFocus (false);
        schemeBox.setTooltip (u ("Pone todas las teclas de ese programa. Después puedes cambiar las que quieras"));
        schemeBox.onChange = [this]
        {
            learning = -1;
            shortcuts.setScheme (static_cast<StudioShortcuts::Scheme> (schemeBox.getSelectedId() - 1));
            refresh (u ("Puestas las teclas de ") + schemeBox.getText() + ".");
        };
        for (auto* c : std::initializer_list<juce::Component*> { &intro, &status, &list, &resetAllButton, &schemeCaption, &schemeBox })
            addAndMakeVisible (*c);
        setWantsKeyboardFocus (true);
        setSize (760, 620);
        list.updateContent();
    }

    ShortcutsPanel::~ShortcutsPanel() { list.setModel (nullptr); }

    int ShortcutsPanel::getNumRows() { return static_cast<int> (StudioShortcuts::all().size()); }

    juce::Component* ShortcutsPanel::refreshComponentForRow (int row, bool, juce::Component* existing)
    {
        if (! juce::isPositiveAndBelow (row, getNumRows()))
        {
            delete existing;
            return nullptr;
        }
        auto* r = dynamic_cast<Row*> (existing);
        if (r == nullptr)
        {
            delete existing;
            r = new Row (*this);
        }
        r->show (row);
        return r;
    }

    void ShortcutsPanel::startLearning (int index)
    {
        learning = index;
        grabKeyboardFocus();
        refresh (index >= 0 ? u ("Esperando la tecla nueva (Esc: dejarlo como estaba)") : juce::String());
    }

    void ShortcutsPanel::refresh (const juce::String& message)
    {
        status.setText (message, juce::dontSendNotification);
        // Lo pide el propio botón de una fila: la lista se rehace cuando haya terminado
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShortcutsPanel> (this)]
        {
            if (safe != nullptr)
                safe->list.updateContent();
        });
    }

    bool ShortcutsPanel::keyPressed (const juce::KeyPress& pressed)
    {
        if (learning < 0)
            return false;
        const int index = std::exchange (learning, -1);
        if (pressed.isKeyCode (juce::KeyPress::escapeKey) && pressed.getModifiers().getRawFlags() == 0)
        {
            refresh();
            return true;
        }
        if (const auto problem = StudioShortcuts::reserved (pressed); problem.isNotEmpty())
        {
            learning = index;
            refresh (problem);
            return true;
        }
        const auto& info = StudioShortcuts::all()[static_cast<size_t> (index)];
        const auto previous = shortcuts.find (pressed);
        shortcuts.set (info.command, pressed);
        auto message = u (info.name) + ": " + StudioShortcuts::text (pressed) + ".";
        if (previous != StudioCommand::none && previous != info.command)
            message << " " << (shortcuts.keysFor (previous).empty() ? u ("Se queda sin tecla: ") : u ("Antes era también de: "))
                    << u (StudioShortcuts::info (previous).name) << ".";
        refresh (message);
        return true;
    }

    void ShortcutsPanel::paint (juce::Graphics& g) { ui::drawPageBackground (g, getLocalBounds().toFloat()); }

    void ShortcutsPanel::resized()
    {
        auto area = getLocalBounds().reduced (16, 12);
        intro.setBounds (area.removeFromTop (26));
        area.removeFromTop (4);
        auto chooser = area.removeFromTop (30);
        schemeCaption.setBounds (chooser.removeFromLeft (150));
        schemeBox.setBounds (chooser.removeFromLeft (300).reduced (0, 1));
        auto bottom = area.removeFromBottom (32);
        resetAllButton.setBounds (bottom.removeFromRight (150));
        status.setBounds (bottom.withTrimmedRight (10));
        area.removeFromBottom (8);
        list.setBounds (area.withTrimmedTop (6));
    }
}
