#include "modules/editor/EditorProcessPanel.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr int knobWidth = 70, knobHeight = 84, knobGap = 6;
    }

    /** Mando giratorio con su nombre encima y el valor debajo (doble clic: valor neutro). */
    struct EditorProcessPanel::Knob final : public juce::Component
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label caption;

        Knob()
        {
            caption.setFont (ui::makeFont (11.5f, true));
            caption.setColour (juce::Label::textColourId, ui::Colours::textDim);
            caption.setJustificationType (juce::Justification::centred);
            caption.setMinimumHorizontalScale (0.6f);
            slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, knobWidth, 16);
            addAndMakeVisible (slider);
            addAndMakeVisible (caption);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            caption.setBounds (r.removeFromTop (14));
            slider.setBounds (r);
        }
    };

    /** Ventana no modal con la pedalera del editor (se cierra escondiéndose). */
    class EditorProcessPanel::EffectsWindow final : public juce::DocumentWindow
    {
    public:
        explicit EffectsWindow (PedalboardComponent& board)
            : juce::DocumentWindow (u ("Efectos del editor"), ui::Colours::background, juce::DocumentWindow::closeButton)
        {
            setUsingNativeTitleBar (true);
            setContentNonOwned (&board, false);
            setResizable (true, false);
            setResizeLimits (520, 250, 4000, 1200);
            centreWithSize (920, 300);
        }
        void closeButtonPressed() override { setVisible (false); }
    };

    EditorProcessPanel::Knob& EditorProcessPanel::addKnob (const char* name, double min, double max, double step, double centre,
                                                           double reset, const char* help)
    {
        auto k = std::make_unique<Knob>();
        k->caption.setText (u (name), juce::dontSendNotification);
        k->slider.setRange (min, max, step);
        if (centre > min && centre < max)
            k->slider.setSkewFactorFromMidPoint (centre);
        k->slider.setValue (reset, juce::dontSendNotification);
        k->slider.setDoubleClickReturnValue (true, reset);
        k->slider.onValueChange = [this] { if (onChange) onChange(); };
        ui::setHelp (k->slider, u (name) + "\n" + u (help) + u ("\nDoble clic: vuelve a su valor neutro."));
        addAndMakeVisible (*k);
        knobs.push_back (std::move (k));
        return *knobs.back();
    }

    EditorProcessPanel::EditorProcessPanel (studio::StudioEngine& studio, library::LibraryManager& library)
        : pedalboard (studio, library)
    {
        ui::styleSectionHeader (title, u ("PROCESAR"));
        addAndMakeVisible (title);
        hint.setFont (ui::makeFont (12.5f));
        hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        hint.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (hint);

        collapseButton.setWantsKeyboardFocus (false);
        collapseButton.onClick = [this]
        {
            setCollapsed (! collapsed);
            if (onCollapseChanged)
                onCollapseChanged();
        };
        addAndMakeVisible (collapseButton);

        previewToggle.setButtonText (u ("Escuchar con los cambios"));
        previewToggle.setToggleState (true, juce::dontSendNotification);
        previewToggle.setWantsKeyboardFocus (false);
        previewToggle.onClick = [this] { if (onPreviewToggled) onPreviewToggled(); };
        ui::setHelp (previewToggle, u ("Escuchar con los cambios\nAl reproducir se oye el archivo con los mandos y los efectos de este panel, "
                                       "sin tocarlo. Para escribirlos en el archivo, pulsa «Aplicar»."));
        resetButton.setButtonText (u ("Restablecer"));
        resetButton.setTooltip (u ("Todos los mandos a su valor neutro y quitar los efectos"));
        resetButton.setWantsKeyboardFocus (false);
        resetButton.onClick = [this] { if (onReset) onReset(); };
        applyButton.setButtonText (u ("Aplicar a todo"));
        applyButton.setWantsKeyboardFocus (false);
        applyButton.onClick = [this] { if (onApply) onApply(); };
        ui::setPrimary (applyButton);
        ui::setHelp (applyButton, u ("Aplicar\nEscribe los mandos y los efectos en la selección (o en todo el archivo si no hay selección). "
                                     "Se puede deshacer con Ctrl+Z."));
        for (auto* c : std::initializer_list<juce::Component*> { &previewToggle, &resetButton, &applyButton })
            addAndMakeVisible (*c);

        gain = &addKnob ("Volumen", -editorfx::Settings::maxGainDb, editorfx::Settings::maxGainDb, 0.1, 0.0, 0.0,
                         "Sube o baja el volumen en dB. +6 dB es el doble de amplitud; cuidado con pasar de 0 dBFS (se oye roto).");
        gain->slider.setTextValueSuffix (" dB");
        pan = &addKnob ("Panorama", -100.0, 100.0, 1.0, 0.0, 0.0,
                        "Lleva el sonido hacia la izquierda o la derecha (baja el lado contrario). Solo en archivos estéreo.");
        pan->slider.textFromValueFunction = [] (double v)
        {
            const int x = juce::roundToInt (v);
            return x == 0 ? u ("Centro") : (x < 0 ? u ("Izq. ") : u ("Der. ")) + juce::String (std::abs (x));
        };
        pan->slider.valueFromTextFunction = [] (const juce::String& t)
        {
            const auto lower = t.toLowerCase();
            const double v = std::abs (t.retainCharacters ("0123456789").getDoubleValue());
            return lower.startsWith ("i") ? -v : v;
        };
        pan->slider.updateText();
        tempo = &addKnob ("Tempo", editorfx::Settings::minTempo * 100.0, editorfx::Settings::maxTempo * 100.0, 1.0, 100.0, 100.0,
                          "Más rápido o más lento sin cambiar el tono (100 % = igual).");
        tempo->slider.setTextValueSuffix (" %");
        semitones = &addKnob ("Tono", -editorfx::Settings::maxSemitones, editorfx::Settings::maxSemitones, 1.0, 0.0, 0.0,
                              "Más agudo o más grave en semitonos sin cambiar el tempo (12 = una octava).");
        semitones->slider.setTextValueSuffix (" st");
        cents = &addKnob ("Ajuste fino", -100.0, 100.0, 1.0, 0.0, 0.0,
                          "Afinar en cents (100 cents = un semitono). Útil para llevar una grabación a 440 Hz.");
        cents->slider.setTextValueSuffix (" c");
        speed = &addKnob ("Velocidad", editorfx::Settings::minSpeed * 100.0, editorfx::Settings::maxSpeed * 100.0, 1.0, 100.0, 100.0,
                          "Como acelerar o frenar una cinta: cambian el tempo y el tono a la vez (200 % = el doble de rápido y una octava más agudo).");
        speed->slider.setTextValueSuffix (" %");

        ui::styleSectionHeader (effectsTitle, u ("EFECTOS"));
        addAndMakeVisible (effectsTitle);
        effectsSummary.setFont (ui::makeFont (13.0f));
        effectsSummary.setColour (juce::Label::textColourId, ui::Colours::text);
        effectsSummary.setJustificationType (juce::Justification::topLeft);
        effectsSummary.setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (effectsSummary);
        effectsButton.setButtonText (u ("Pedalera de efectos..."));
        effectsButton.setWantsKeyboardFocus (false);
        effectsButton.onClick = [this] { showEffectsWindow(); };
        ui::setHelp (effectsButton, u ("Pedalera de efectos\nAbre una ventana con los mismos 21 pedales y presets que el estudio "
                                       "(reverb, eco, compresor, ecualizador, afinación de voz...) y los plugins VST3 de efecto. "
                                       "Se oyen al reproducir y se escriben con «Aplicar»."));
        addAndMakeVisible (effectsButton);
        setEffectsSummary ({}, 0);

        setCollapsed (false);
    }

    EditorProcessPanel::~EditorProcessPanel()
    {
        effectsWindow = nullptr;      // antes que la pedalera que muestra
    }

    void EditorProcessPanel::showEffectsWindow()
    {
        if (effectsWindow == nullptr)
            effectsWindow = std::make_unique<EffectsWindow> (pedalboard);
        effectsWindow->setVisible (true);
        effectsWindow->toFront (true);
    }

    void EditorProcessPanel::hideEffectsWindow()
    {
        if (effectsWindow != nullptr)
            effectsWindow->setVisible (false);
    }

    bool EditorProcessPanel::isEffectsWindowVisible() const noexcept
    {
        return effectsWindow != nullptr && effectsWindow->isVisible();
    }

    juce::Component* EditorProcessPanel::getEffectsWindow() const noexcept
    {
        return effectsWindow.get();
    }

    void EditorProcessPanel::setEffectsSummary (const juce::StringArray& active, int total)
    {
        juce::String text;
        if (total == 0)
            text = u ("Sin efectos. Abre la pedalera para añadir reverb, eco, compresor, ecualizador, afinación de voz o un plugin VST3.");
        else if (active.isEmpty())
            text = u ("Todos los pedales están apagados (") + juce::String (total) + ").";
        else
            text = active.joinIntoString (u (" → ")) + (active.size() < total ? u ("  (") + juce::String (total - active.size()) + u (" apagado(s))") : juce::String());
        effectsSummary.setText (text, juce::dontSendNotification);
        effectsButton.setButtonText (total > 0 ? u ("Pedalera (") + juce::String (total) + u (")...") : u ("Pedalera de efectos..."));
    }

    editorfx::Settings EditorProcessPanel::getSettings() const
    {
        editorfx::Settings s;
        s.gainDb = gain->slider.getValue();
        s.pan = pan->slider.isEnabled() ? pan->slider.getValue() / 100.0 : 0.0;
        s.tempo = tempo->slider.getValue() / 100.0;
        s.semitones = semitones->slider.getValue() + cents->slider.getValue() / 100.0;
        s.speed = speed->slider.getValue() / 100.0;
        return s.clamped();
    }

    void EditorProcessPanel::setSettings (const editorfx::Settings& in)
    {
        const auto s = in.clamped();
        gain->slider.setValue (s.gainDb, juce::dontSendNotification);
        pan->slider.setValue (s.pan * 100.0, juce::dontSendNotification);
        tempo->slider.setValue (s.tempo * 100.0, juce::dontSendNotification);
        const double whole = std::trunc (s.semitones);
        semitones->slider.setValue (whole, juce::dontSendNotification);
        cents->slider.setValue (std::round ((s.semitones - whole) * 100.0), juce::dontSendNotification);
        speed->slider.setValue (s.speed * 100.0, juce::dontSendNotification);
    }

    void EditorProcessPanel::setPreviewOn (bool on)
    {
        previewToggle.setToggleState (on, juce::dontSendNotification);
    }

    void EditorProcessPanel::update (bool hasAudio, bool stereo, bool hasSelection, bool idle, bool hasChanges)
    {
        pan->slider.setEnabled (stereo);
        pan->setAlpha (stereo ? 1.0f : 0.5f);
        applyButton.setButtonText (hasSelection ? u ("Aplicar a la selección") : u ("Aplicar a todo"));
        applyButton.setEnabled (hasAudio && idle && hasChanges);
        resetButton.setEnabled (idle);
        hint.setText (! hasAudio ? juce::String()
                      : hasChanges ? (isPreviewOn() ? u ("Se oye con los cambios; el archivo no cambia hasta «Aplicar».")
                                                    : u ("Escucha previa apagada: suena el archivo tal cual."))
                                   : u ("Mueve un mando o añade un efecto: lo oyes al reproducir y lo escribes con «Aplicar»."),
                      juce::dontSendNotification);
    }

    void EditorProcessPanel::setCollapsed (bool shouldCollapse)
    {
        collapsed = shouldCollapse;
        collapseButton.setIcon (collapsed ? ui::Icon::chevronRight : ui::Icon::chevronLeft);
        collapseButton.setTooltip (collapsed ? u ("Mostrar el panel Procesar") : u ("Ocultar el panel Procesar"));
        for (auto& k : knobs)
            k->setVisible (! collapsed);
        for (auto* c : std::initializer_list<juce::Component*> { &effectsTitle, &effectsSummary, &effectsButton })
            c->setVisible (! collapsed);
        resized();
        repaint();
    }

    void EditorProcessPanel::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().toFloat(), true, 10.0f);
    }

    void EditorProcessPanel::resized()
    {
        auto area = getLocalBounds().reduced (12, 8);
        auto header = area.removeFromTop (30);
        collapseButton.setBounds (header.removeFromLeft (30).reduced (0, 2));
        header.removeFromLeft (6);
        title.setBounds (header.removeFromLeft (100));
        applyButton.setBounds (header.removeFromRight (170).reduced (0, 1));
        header.removeFromRight (6);
        resetButton.setBounds (header.removeFromRight (110).reduced (0, 1));
        header.removeFromRight (10);
        previewToggle.setBounds (header.removeFromRight (200));
        header.removeFromRight (8);
        hint.setBounds (header);
        hint.setVisible (! collapsed && header.getWidth() >= 140);
        if (collapsed)
            return;

        area.removeFromTop (4);
        // Mandos en una fila; a la derecha, el resumen de los efectos y el botón de la pedalera
        for (auto* k : { gain, pan, tempo, semitones, cents, speed })
        {
            k->setBounds (area.removeFromLeft (knobWidth).withHeight (knobHeight));
            area.removeFromLeft (knobGap);
        }
        area.removeFromLeft (12);
        auto fx = area.withHeight (knobHeight);
        auto top = fx.removeFromTop (28);
        effectsButton.setBounds (top.removeFromRight (std::min (200, top.getWidth() / 2)).reduced (0, 1));
        effectsTitle.setBounds (top);
        fx.removeFromTop (4);
        effectsSummary.setBounds (fx);
    }
}
