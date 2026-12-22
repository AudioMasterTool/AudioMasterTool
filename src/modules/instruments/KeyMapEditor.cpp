#include "modules/instruments/KeyMapEditor.h"

#include "dsp/NoteUtils.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <array>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String raw (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }

        juce::String noteName (int note)
        {
            return raw (dsp::noteNameWithOctave (note, dsp::defaultNaming()));
        }

        bool isBlack (int note)
        {
            const int n = note % 12;
            return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
        }
    }

    // =========================================================================
    class KeyMapEditor::KeysView final : public juce::Component
    {
    public:
        explicit KeysView (KeyMapEditor& e) : editor (e) {}
        ~KeysView() override { release(); }

        void paint (juce::Graphics& g) override
        {
            // Teclas que tienen algún sonido: el resto se ve apagado.
            std::array<bool, 128> used {};
            for (const auto& r : editor.rows)
                if (r.onKeyboard)
                    for (int n = r.low; n <= r.high; ++n)
                        used[static_cast<size_t> (n)] = true;

            const auto* selected = editor.selectedRow();

            for (const bool black : { false, true })
                for (int n = 0; n < 128; ++n)
                {
                    if (isBlack (n) != black)
                        continue;

                    const auto area = keyArea (n);
                    const bool inSound = selected != nullptr && selected->onKeyboard && n >= selected->low && n <= selected->high;
                    auto colour = black ? juce::Colour (0xff17120d) : juce::Colour (0xffe9dfca);
                    if (! used[static_cast<size_t> (n)])
                        colour = black ? juce::Colour (0xff3a332b) : juce::Colour (0xff8b8272);
                    if (inSound)
                        colour = black ? ui::Colours::amber.darker (0.45f) : ui::Colours::amber;
                    if (n == pressed)
                        colour = colour.brighter (0.35f);

                    g.setColour (colour);
                    g.fillRect (area);
                    g.setColour (juce::Colours::black.withAlpha (0.55f));
                    g.drawRect (area, 0.6f);

                    if (selected != nullptr && selected->onKeyboard && ! selected->original.rootFromSample && n == selected->root)
                    {
                        g.setColour (ui::Colours::verdigris);
                        const float d = juce::jmin (area.getWidth() * 0.75f, 9.0f);
                        g.fillEllipse (juce::Rectangle<float> (d, d).withCentre ({ area.getCentreX(), area.getBottom() - d }));
                    }

                    if (! black && n % 12 == 0)
                    {
                        g.setColour (ui::Colours::textDim);
                        g.setFont (ui::makeFont (11.0f));
                        g.drawText (noteName (n), juce::Rectangle<float> (area.getX() - 2.0f, area.getBottom() + 1.0f, 40.0f, 14.0f),
                                    juce::Justification::centredLeft);
                    }
                }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int note = keyAt (e.position);
            if (note < 0)
                return;
            if (editor.placing)
            {
                editor.placeOnKey (note);
                return;
            }
            press (note);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (pressed >= 0)
                if (const int note = keyAt (e.position); note >= 0 && note != pressed)
                    press (note);
        }

        void mouseUp (const juce::MouseEvent&) override { release(); }

    private:
        void press (int note)
        {
            release();
            pressed = note;
            if (editor.onPreview)
                editor.onPreview (note, true);
            repaint();
        }

        void release()
        {
            if (pressed < 0)
                return;
            if (editor.onPreview)
                editor.onPreview (pressed, false);
            pressed = -1;
            repaint();
        }

        juce::Rectangle<float> keyArea (int note) const
        {
            constexpr int whiteBefore[] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
            const float w = static_cast<float> (getWidth()) / 75.0f;    // 75 blancas de Do-1 a Sol9
            const float h = static_cast<float> (getHeight()) - 16.0f;
            const float x = w * static_cast<float> (note / 12 * 7 + whiteBefore[note % 12]);
            return isBlack (note) ? juce::Rectangle<float> (x - w * 0.32f, 0.0f, w * 0.64f, h * 0.6f)
                                  : juce::Rectangle<float> (x, 0.0f, w, h);
        }

        int keyAt (juce::Point<float> p) const
        {
            for (const bool black : { true, false })
                for (int n = 0; n < 128; ++n)
                    if (isBlack (n) == black && keyArea (n).contains (p))
                        return n;
            return -1;
        }

        KeyMapEditor& editor;
        int pressed = -1;
    };

    // =========================================================================
    KeyMapEditor::KeyMapEditor (const juce::File& sfz)
        : file (sfz), keys (std::make_unique<KeysView> (*this))
    {
        const auto path = file.getFullPathName().toStdString();
        sfzfile::FileCache cache;
        if (sfzfile::read (path, document, cache))
        {
            const auto saved = sfzfile::loadChanges (path);

            for (auto& sound : sfzfile::groupSounds (document))
            {
                Row r;
                r.original = sound;
                r.low = sound.low;
                r.high = sound.high;
                r.root = sound.root;
                r.onKeyboard = sound.onKeyboard;

                // Un sonido se cambia entero: basta con mirar los cambios de su primera zona.
                const int first = sound.zones.front();
                for (const auto& c : saved)
                    if (c.zone == first && c.sample == document.zones[static_cast<size_t> (first)].sample)
                    {
                        r.low = c.low;
                        r.high = c.high;
                        r.onKeyboard = c.onKeyboard;
                        r.transpose = c.transpose;
                        if (! c.keepRoot)
                            r.root = c.root;
                    }
                rows.push_back (std::move (r));
            }
        }

        intro.setText (u ("Elige un sonido y cambia las teclas en las que suena. Las capas de fuerza, repeticiones y micrófonos de un "
                          "mismo sonido se mueven juntas. El archivo original no se toca."), juce::dontSendNotification);
        intro.setFont (ui::makeFont (14.0f));
        intro.setColour (juce::Label::textColourId, ui::Colours::textDim);
        intro.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (intro);

        list.setRowHeight (34);
        list.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
        addAndMakeVisible (list);
        addAndMakeVisible (*keys);

        ui::styleCaption (fromCaption, "Desde");
        ui::styleCaption (toCaption, "Hasta");
        ui::styleCaption (rootCaption, "Nota original");
        for (auto* l : { &fromCaption, &toCaption, &rootCaption })
            addAndMakeVisible (l);

        for (auto* box : { &fromBox, &toBox, &rootBox })
        {
            for (int n = 0; n < 128; ++n)
                box->addItem (noteName (n) + "  (" + juce::String (n) + ")", n + 1);
            box->setTextWhenNothingSelected (u ("La de la muestra"));
            addAndMakeVisible (box);
        }
        rootBox.setTooltip (u ("La tecla en la que la muestra suena con su tono real. Cambiarla afina el sonido más grave o más agudo."));

        fromBox.onChange = [this]
        {
            if (auto* r = selectedRow(); r != nullptr && ! updating && fromBox.getSelectedId() > 0)
            {
                r->low = fromBox.getSelectedId() - 1;
                r->high = juce::jmax (r->high, r->low);
                edited();
            }
        };
        toBox.onChange = [this]
        {
            if (auto* r = selectedRow(); r != nullptr && ! updating && toBox.getSelectedId() > 0)
            {
                r->high = toBox.getSelectedId() - 1;
                r->low = juce::jmin (r->low, r->high);
                edited();
            }
        };
        rootBox.onChange = [this]
        {
            if (auto* r = selectedRow(); r != nullptr && ! updating && rootBox.getSelectedId() > 0)
            {
                r->root = rootBox.getSelectedId() - 1;
                edited();
            }
        };

        enabledToggle.setButtonText (u ("Suena en el teclado"));
        enabledToggle.setTooltip (u ("Desmárcalo para que ninguna tecla toque este sonido."));
        enabledToggle.onClick = [this]
        {
            if (auto* r = selectedRow())
            {
                r->onKeyboard = enabledToggle.getToggleState();
                edited();
            }
        };
        addAndMakeVisible (enabledToggle);

        const auto moveButton = [this] (juce::TextButton& b, const char* text, const char* tip, int semitones)
        {
            b.setButtonText (u (text));
            b.setTooltip (u (tip));
            b.onClick = [this, semitones] { move (semitones); };
            addAndMakeVisible (b);
        };
        moveButton (octaveDown,   "−8ª", "Mover una octava hacia abajo, con el mismo tono", -12);
        moveButton (semitoneDown, "−1",  "Mover una tecla hacia abajo, con el mismo tono", -1);
        moveButton (semitoneUp,   "+1",  "Mover una tecla hacia arriba, con el mismo tono", 1);
        moveButton (octaveUp,     "+8ª", "Mover una octava hacia arriba, con el mismo tono", 12);

        placeButton.setIcon (ui::Icon::piano);
        placeButton.setTooltip (u ("Pulsa este botón y luego una tecla (en el dibujo o en tu teclado MIDI): el sonido se queda solo en ella, con el mismo tono."));
        placeButton.onClick = [this] { setPlacing (! placing); };

        restoreButton.setButtonText (u ("Restaurar este"));
        restoreButton.setIcon (ui::Icon::undo);
        restoreButton.onClick = [this] { restore (false); };

        restoreAllButton.setButtonText (u ("Restaurar todos"));
        restoreAllButton.setIcon (ui::Icon::undo);
        restoreAllButton.onClick = [this] { restore (true); };

        saveButton.setButtonText (u ("Guardar y probar"));
        saveButton.setIcon (ui::Icon::save);
        ui::setPrimary (saveButton);
        saveButton.onClick = [this] { save(); };

        for (auto* b : { &placeButton, &restoreButton, &restoreAllButton, &saveButton })
            addAndMakeVisible (b);

        status.setFont (ui::makeFont (13.0f));
        status.setColour (juce::Label::textColourId, ui::Colours::textDim);
        addAndMakeVisible (status);

        setPlacing (false);
        list.updateContent();
        list.selectRow (0);
        refreshControls();
        setWantsKeyboardFocus (true);
        setSize (860, 620);
    }

    KeyMapEditor::~KeyMapEditor() = default;

    KeyMapEditor::Row* KeyMapEditor::selectedRow()
    {
        const int i = list.getSelectedRow();
        return i >= 0 && i < static_cast<int> (rows.size()) ? &rows[static_cast<size_t> (i)] : nullptr;
    }

    // -------------------------------------------------------------------------
    void KeyMapEditor::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        if (row < 0 || row >= static_cast<int> (rows.size()))
            return;
        const auto& r = rows[static_cast<size_t> (row)];

        if (selected)
            g.fillAll (ui::Colours::brass.withAlpha (0.18f));
        g.setColour (ui::Colours::brassDark.withAlpha (0.25f));
        g.fillRect (8, height - 1, width - 16, 1);

        auto area = juce::Rectangle<int> (0, 0, width, height).reduced (12, 0);
        const auto where = ! r.onKeyboard ? u ("Sin tecla")
                         : r.low == r.high ? noteName (r.low)
                                           : noteName (r.low) + ui::utf8 (" – ") + noteName (r.high);
        g.setColour (r.changed() ? ui::Colours::amber : ui::Colours::verdigris);
        g.setFont (ui::makeFont (14.0f, true));
        g.drawFittedText (where, area.removeFromRight (150), juce::Justification::centredRight, 1, 0.8f);

        juce::String detail;
        const int samples = static_cast<int> (r.original.zones.size());
        detail << samples << (samples == 1 ? u (" muestra") : u (" muestras"));
        if (! r.original.articulation.empty())
            detail << ui::utf8 ("  ·  ") << u ("articulación ") << raw (r.original.articulation);
        g.setColour (ui::Colours::textDim);
        g.setFont (ui::makeFont (12.5f));
        g.drawFittedText (detail, area.removeFromRight (190), juce::Justification::centredRight, 1, 0.8f);

        area.removeFromRight (8);
        g.setColour (r.onKeyboard ? ui::Colours::text : ui::Colours::textDim);
        g.setFont (ui::makeFont (14.5f, true));
        g.drawFittedText (raw (r.original.name), area, juce::Justification::centredLeft, 1, 0.75f);
    }

    juce::String KeyMapEditor::getTooltipForRow (int row)
    {
        if (row < 0 || row >= static_cast<int> (rows.size()))
            return {};
        const auto& r = rows[static_cast<size_t> (row)];
        return raw (document.zones[static_cast<size_t> (r.original.zones.front())].sample);
    }

    void KeyMapEditor::selectedRowsChanged (int)
    {
        setPlacing (false);
        refreshControls();
    }

    void KeyMapEditor::refreshControls()
    {
        const juce::ScopedValueSetter<bool> guard (updating, true);
        const auto* r = selectedRow();
        const bool playable = r != nullptr && r->onKeyboard;

        fromBox.setSelectedId (r != nullptr ? r->low + 1 : 0, juce::dontSendNotification);
        toBox.setSelectedId (r != nullptr ? r->high + 1 : 0, juce::dontSendNotification);
        rootBox.setSelectedId (r != nullptr && ! r->original.rootFromSample ? r->root + 1 : 0, juce::dontSendNotification);
        enabledToggle.setToggleState (playable, juce::dontSendNotification);

        enabledToggle.setEnabled (r != nullptr);
        placeButton.setEnabled (r != nullptr);
        for (auto* c : std::initializer_list<juce::Component*> { &fromBox, &toBox, &octaveDown, &semitoneDown, &semitoneUp, &octaveUp })
            c->setEnabled (playable);
        rootBox.setEnabled (playable && ! r->original.rootFromSample);
        restoreButton.setEnabled (r != nullptr && r->changed());

        int changedCount = 0;
        for (const auto& row : rows)
            changedCount += row.changed() ? 1 : 0;
        restoreAllButton.setEnabled (changedCount > 0);
        saveButton.setEnabled (dirty);
        status.setText (dirty ? u ("Hay cambios sin guardar")
                              : changedCount > 0 ? u ("Sonidos cambiados: ") + juce::String (changedCount) : juce::String(),
                        juce::dontSendNotification);
        keys->repaint();
    }

    void KeyMapEditor::edited()
    {
        dirty = true;
        list.repaint();
        refreshControls();
    }

    // -------------------------------------------------------------------------
    void KeyMapEditor::move (int semitones)
    {
        auto* r = selectedRow();
        if (r == nullptr || r->low + semitones < 0 || r->high + semitones > 127)
            return;

        // La nota original se mueve lo mismo para que el tono no cambie; si se saldría del teclado, no se mueve nada.
        if (! r->original.rootFromSample && (r->root + semitones < 0 || r->root + semitones > 127))
            return;

        r->low += semitones;
        r->high += semitones;
        if (r->original.rootFromSample)
            r->transpose -= semitones;
        else
            r->root += semitones;
        edited();
    }

    void KeyMapEditor::placeOnKey (int note)
    {
        auto* r = selectedRow();
        setPlacing (false);
        if (r == nullptr)
            return;

        // Suena como sonaba en su nota original (si estaba dentro de sus teclas) o, si no, en su primera tecla.
        const bool rootInside = ! r->original.rootFromSample && r->root >= r->low && r->root <= r->high;
        const int from = rootInside ? r->root : r->low;
        if (r->original.rootFromSample)
            r->transpose -= note - from;
        else
            r->root = juce::jlimit (0, 127, r->root + note - from);
        r->low = r->high = note;
        r->onKeyboard = true;
        edited();
    }

    void KeyMapEditor::setPlacing (bool shouldPlace)
    {
        placing = shouldPlace && selectedRow() != nullptr;
        placeButton.setButtonText (placing ? u ("Pulsa una tecla…") : u ("Poner en una tecla"));
        placeButton.setToggleState (placing, juce::dontSendNotification);
    }

    void KeyMapEditor::notePlayed (int note)
    {
        if (placing && note >= 0 && note < 128)
            placeOnKey (note);
    }

    void KeyMapEditor::restore (bool all)
    {
        const auto reset = [] (Row& r)
        {
            r.low = r.original.low;
            r.high = r.original.high;
            r.root = r.original.root;
            r.onKeyboard = r.original.onKeyboard;
            r.transpose = 0;
        };

        if (all)
            for (auto& r : rows)
                reset (r);
        else if (auto* r = selectedRow())
            reset (*r);
        edited();
    }

    bool KeyMapEditor::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::escapeKey && placing)
        {
            setPlacing (false);
            return true;
        }
        if (key == juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 0) && dirty)
        {
            save();
            return true;
        }
        return false;
    }

    // -------------------------------------------------------------------------
    std::vector<sfzfile::KeyChange> KeyMapEditor::currentChanges() const
    {
        std::vector<sfzfile::KeyChange> changes;
        for (const auto& r : rows)
        {
            if (! r.changed())
                continue;
            for (const int zone : r.original.zones)
            {
                sfzfile::KeyChange c;
                c.zone = zone;
                c.sample = document.zones[static_cast<size_t> (zone)].sample;
                c.low = r.low;
                c.high = r.high;
                c.root = r.root;
                c.keepRoot = r.original.rootFromSample;
                c.onKeyboard = r.onKeyboard;
                c.transpose = r.transpose;
                changes.push_back (std::move (c));
            }
        }
        return changes;
    }

    bool KeyMapEditor::save()
    {
        const auto changes = currentChanges();
        const juce::File target (raw (sfzfile::changesFileFor (file.getFullPathName().toStdString())));

        bool ok = true;
        if (changes.empty())
        {
            ok = ! target.existsAsFile() || target.deleteFile();
        }
        else
        {
            juce::TemporaryFile temp (target);
            ok = temp.getFile().replaceWithText (raw (sfzfile::changesToText (changes)), false, false, "\n")
                 && temp.overwriteTargetFileWithTemporary();
        }

        if (! ok)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Teclas del instrumento"),
                                                    u ("No se pudieron guardar los cambios en ") + target.getFullPathName());
            return false;
        }

        dirty = false;
        refreshControls();
        if (onSaved)
            onSaved();
        return true;
    }

    // -------------------------------------------------------------------------
    void KeyMapEditor::paint (juce::Graphics& g)
    {
        ui::drawPageBackground (g, getLocalBounds().toFloat());
        ui::drawRecess (g, list.getBounds().toFloat().expanded (2.0f), 8.0f);
    }

    void KeyMapEditor::resized()
    {
        auto area = getLocalBounds().reduced (18, 14);
        intro.setBounds (area.removeFromTop (42));
        area.removeFromTop (6);

        auto bottom = area.removeFromBottom (38);
        saveButton.setBounds (bottom.removeFromRight (190));
        bottom.removeFromRight (8);
        restoreAllButton.setBounds (bottom.removeFromRight (170));
        bottom.removeFromRight (8);
        restoreButton.setBounds (bottom.removeFromRight (160));
        bottom.removeFromRight (8);
        status.setBounds (bottom);
        area.removeFromBottom (12);

        auto second = area.removeFromBottom (34);
        const int small = 62;
        for (auto* b : { &octaveDown, &semitoneDown, &semitoneUp, &octaveUp })
        {
            b->setBounds (second.removeFromLeft (small));
            second.removeFromLeft (6);
        }
        second.removeFromLeft (10);
        placeButton.setBounds (second.removeFromLeft (210));
        second.removeFromLeft (16);
        enabledToggle.setBounds (second);
        area.removeFromBottom (8);

        auto first = area.removeFromBottom (54);
        const int w = (first.getWidth() - 24) / 3;
        const auto field = [&first, w] (juce::Label& caption, juce::ComboBox& box)
        {
            auto column = first.removeFromLeft (w);
            first.removeFromLeft (12);
            caption.setBounds (column.removeFromTop (20));
            box.setBounds (column.removeFromTop (32));
        };
        field (fromCaption, fromBox);
        field (toCaption, toBox);
        field (rootCaption, rootBox);
        area.removeFromBottom (8);

        keys->setBounds (area.removeFromBottom (92));
        area.removeFromBottom (12);
        list.setBounds (area.reduced (2));
    }
}
