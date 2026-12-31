#include "modules/studio/PedalboardComponent.h"
#include "core/DataFolder.h"
#include "modules/studio/StudioDrop.h"

#include "core/Paths.h"
#include "fx/ImpulseFile.h"
#include "i18n/I18n.h"

#include "modules/studio/VoiceAssistant.h"

#include "dsp/fx/Clipper.h"
#include "dsp/fx/Presets.h"
#include "dsp/fx/Sidechain.h"
#include "dsp/fx/Utility.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/EffectHelp.h"
#include "ui/EqCurveView.h"
#include "ui/Help.h"

#include <algorithm>
#include <map>
#include <utility>

#include <optional>

namespace amt::modules
{
    namespace
    {
        constexpr int knobSize = 50;
        constexpr int knobColumn = 62;
        constexpr int titleHeight = 26;
        constexpr int footHeight = 46;

        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        // Nombres de mandos y categorías de los pedales: «Tiempo» o «Tono» significan otra cosa en el resto del programa.
        juce::String fxText (const char* text) { return juce::String::fromUTF8 (amt::i18n::trc ("efecto", text)); }

        juce::String formatValue (const dsp::fx::ParamInfo& p, double v)
        {
            const juce::String unit = u (p.unit);
            if (unit == "%")
                return juce::String (juce::roundToInt (v * 100.0)) + " %";
            if (unit == "Hz" && v >= 1000.0)
                return juce::String (v / 1000.0, 2) + " kHz";
            if (unit == "ms" && v >= 1000.0)
                return juce::String (v / 1000.0, 2) + " s";
            if (unit == "ms")
                return juce::String (v, v < 10.0 ? 2 : v < 100.0 ? 1 : 0) + " ms";
            const int decimals = (p.max - p.min) <= 2.0f ? 2 : ((p.max - p.min) <= 30.0f ? 1 : 0);
            return juce::String (v, decimals) + (unit.isNotEmpty() ? " " + unit : juce::String());
        }

        /** Valor escrito a mano: «-3,5», «2.5k», «120 Hz», «50 %». */
        std::optional<double> parseValue (const dsp::fx::ParamInfo& p, const juce::String& typed)
        {
            const auto text = typed.trim().toLowerCase().replaceCharacter (',', '.');
            const auto number = text.initialSectionContainingOnly ("+-.0123456789");
            if (! number.containsAnyOf ("0123456789"))
                return {};
            const auto suffix = text.substring (number.length()).trim();
            double v = number.getDoubleValue();
            const juce::String unit = u (p.unit);
            if (unit == "%")
                v /= 100.0;
            else if ((unit == "Hz" && suffix.startsWithChar ('k')) || (unit == "ms" && suffix == "s"))
                v *= 1000.0;
            return juce::jlimit (static_cast<double> (p.min), static_cast<double> (p.max), v);
        }

        /** Mando giratorio en el que el botón derecho permite escribir el valor exacto. */
        class Knob final : public juce::Slider
        {
        public:
            Knob() : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox) {}
            std::function<void()> onType;

            void mouseDown (const juce::MouseEvent& e) override
            {
                typing = e.mods.isPopupMenu() && onType != nullptr;
                if (typing)
                    onType();
                else
                    juce::Slider::mouseDown (e);
            }
            void mouseDrag (const juce::MouseEvent& e) override { if (! typing) juce::Slider::mouseDrag (e); }
            void mouseUp (const juce::MouseEvent& e) override   { if (! typing) juce::Slider::mouseUp (e); }

        private:
            bool typing = false;
        };

        /** Pide un valor escrito para un mando y se lo pone. */
        void askForValue (juce::Slider& slider, const dsp::fx::ParamInfo& info, const juce::String& title)
        {
            auto* window = new juce::AlertWindow (title, u ("Mínimo ") + formatValue (info, info.min) + u (", máximo ") + formatValue (info, info.max),
                                                  juce::MessageBoxIconType::NoIcon, &slider);
            window->addTextEditor ("value", formatValue (info, slider.getValue()));
            window->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            window->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<juce::Slider> safe (&slider);
            window->enterModalState (true, juce::ModalCallbackFunction::create ([window, safe, info] (int ok)
            {
                if (ok == 0 || safe == nullptr)
                    return;
                if (const auto v = parseValue (info, window->getTextEditorContents ("value")))
                    safe->setValue (*v, juce::sendNotificationSync);
            }), true);
            if (auto* editor = window->getTextEditor ("value"))
            {
                editor->selectAll();
                editor->grabKeyboardFocus();
            }
        }

        std::unique_ptr<juce::XmlElement> presetToXml (const dsp::fx::Preset& preset)
        {
            auto chainXml = std::make_unique<juce::XmlElement> ("CHAIN");
            for (const auto& pedal : preset.pedals)
            {
                auto* px = chainXml->createNewChildElement ("PEDAL");
                px->setAttribute ("type", juce::String (pedal.effectId));
                px->setAttribute ("bypass", pedal.bypassed);
                for (const auto& [id, value] : pedal.values)
                {
                    auto* p = px->createNewChildElement ("PARAM");
                    p->setAttribute ("id", juce::String (id));
                    p->setAttribute ("value", static_cast<double> (value));
                }
            }
            return chainXml;
        }
    }

    // =====================================================================================
    class PedalboardComponent::PluginWindow final : public juce::DocumentWindow
    {
    public:
        PluginWindow (juce::AudioProcessorEditor* editor, const juce::String& name, std::function<void()> onCloseRequest)
            : juce::DocumentWindow (name, ui::Colours::background, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
              onClose (std::move (onCloseRequest))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            setResizable (editor->isResizable(), false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            if (onClose)
                onClose();
        }

    private:
        std::function<void()> onClose;
    };

    // =====================================================================================
    /** Ventana con la curva y el espectro del EQ paramétrico. */
    class CurveWindow final : public juce::DocumentWindow
    {
    public:
        CurveWindow (dsp::fx::ParametricEq& eq, const juce::String& name, std::function<void (int, float)> setValue,
                     std::function<void()> onGestureEnd, std::function<void (int)> onParam, std::function<void()> onCloseRequest)
            : juce::DocumentWindow (name, ui::Colours::background, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
              onClose (std::move (onCloseRequest))
        {
            setUsingNativeTitleBar (true);
            auto* view = new ui::EqCurveView (eq);
            view->setValue = std::move (setValue);
            view->onGestureEnd = std::move (onGestureEnd);
            view->onParamChanged = std::move (onParam);
            view->setSize (760, 360);
            setContentOwned (view, true);
            setResizable (true, true);
            setResizeLimits (480, 240, 1800, 900);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            if (onClose)
                onClose();
        }

    private:
        std::function<void()> onClose;
    };

    // =====================================================================================
    /** Medidor de dB que se quitan (sidechain, recortador): se llena de derecha a izquierda. */
    class ReductionMeter final : public juce::Component, private juce::Timer
    {
    public:
        ReductionMeter (std::function<float()> readDb, float fullScaleDb, const fx::ChainSlot& c)
            : read (std::move (readDb)), fullScale (fullScaleDb), slot (c) { startTimerHz (25); }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat().reduced (1.0f);
            const auto bar = area.removeFromTop (area.getHeight() * 0.42f);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRoundedRectangle (bar, 3.0f);
            const float proportion = juce::jlimit (0.0f, 1.0f, shown / fullScale);
            if (proportion > 0.0f)
            {
                g.setColour (ui::Colours::amber);
                g.fillRoundedRectangle (bar.withLeft (bar.getRight() - bar.getWidth() * proportion), 3.0f);
            }
            g.setColour (ui::Colours::text);
            g.setFont (ui::makeFont (11.5f));
            g.drawText ((shown >= 0.05f ? "-" : "") + juce::String (shown, 1) + " dB", area, juce::Justification::centred);
        }

    private:
        void timerCallback() override
        {
            // Sube al momento y baja con un poco de inercia, para que se pueda leer
            const float measured = read();
            const float now = slot.isBypassed() ? 0.0f : measured;
            float next = now > shown ? now : now + 0.6f * (shown - now);
            if (next < 0.05f)
                next = 0.0f;
            const bool visible = std::abs (next - shown) > 0.02f;
            shown = next;
            if (visible)
                repaint();
        }

        std::function<float()> read;
        const float fullScale;
        const fx::ChainSlot& slot;
        float shown = 0.0f;
    };

    /** Medidor de correlación entre los dos lados: de -1 (se cancela en mono) a +1 (mono). */
    class CorrelationMeter final : public juce::Component, private juce::Timer
    {
    public:
        CorrelationMeter (const dsp::fx::Utility& u, const fx::ChainSlot& c) : effect (u), slot (c) { startTimerHz (20); }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat().reduced (1.0f);
            const auto bar = area.removeFromTop (area.getHeight() * 0.42f);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRoundedRectangle (bar, 3.0f);
            const bool heard = shown <= 1.0f;
            if (heard)
            {
                const float x = juce::jmap (shown, -1.0f, 1.0f, bar.getX() + 2.0f, bar.getRight() - 2.0f);
                g.setColour (shown < 0.0f ? ui::Colours::bad : ui::Colours::amber);
                g.fillRect (juce::Rectangle<float> (std::min (x, bar.getCentreX()), bar.getY() + 1.0f, std::abs (x - bar.getCentreX()), bar.getHeight() - 2.0f));
            }
            g.setColour (ui::Colours::textDim);
            g.fillRect (juce::Rectangle<float> (1.0f, bar.getHeight()).withCentre (bar.getCentre()));
            g.setColour (ui::Colours::text);
            g.setFont (ui::makeFont (11.5f));
            g.drawText (heard ? (shown > 0.0f ? "+" : "") + juce::String (shown, 2) : juce::String ("-"), area, juce::Justification::centred);
        }

    private:
        void timerCallback() override
        {
            const float now = slot.isBypassed() ? dsp::fx::Utility::silentCorrelation : effect.currentCorrelation();
            if (std::abs (now - shown) > 0.004f)
            {
                shown = now;
                repaint();
            }
        }

        const dsp::fx::Utility& effect;
        const fx::ChainSlot& slot;
        float shown = dsp::fx::Utility::silentCorrelation;
    };

    // =====================================================================================
    /** Un pedal: carcasa, mandos, conmutador de pie con piloto y botones de orden. */
    class PedalboardComponent::Pedal final : public juce::Component
    {
    public:
        Pedal (PedalboardComponent& o, std::shared_ptr<fx::ChainSlot> s, int i) : owner (o), keep (std::move (s)), slot (*keep), index (i)
        {
            if (auto* builtin = dynamic_cast<fx::BuiltinSlot*> (&slot))
            {
                auto& effect = builtin->getEffect();
                const auto& d = effect.descriptor();
                colour = juce::Colour (d.colour);
                ui::setHelp (*this, u (d.name) + "\n" + ui::effectHelp (d.id));
                if (auto* sidechain = dynamic_cast<dsp::fx::SidechainCompressor*> (&effect))
                    addKeyControls (sidechain);

                for (int p = 0; p < effect.numParams(); ++p)
                {
                    const auto& info = d.params[static_cast<size_t> (p)];
                    auto control = std::make_unique<Control>();
                    control->label.setText (fxText (info.name), juce::dontSendNotification);
                    control->label.setFont (ui::makeFont (11.5f));
                    control->label.setJustificationType (juce::Justification::centred);
                    control->label.setColour (juce::Label::textColourId, ui::Colours::text);
                    control->label.setMinimumHorizontalScale (0.6f);
                    addAndMakeVisible (control->label);
                    auto controlHelp = fxText (info.name) + " (" + u (d.name) + ")";
                    if (const auto explained = ui::paramHelp (d.id, info.id); explained.isNotEmpty())
                        controlHelp << "\n" << explained;
                    ui::setHelp (control->label, controlHelp);

                    if (! info.choices.empty())
                    {
                        control->choice = std::make_unique<juce::ComboBox>();
                        auto& box = *control->choice;
                        for (size_t c = 0; c < info.choices.size(); ++c)
                            box.addItem (u (info.choices[c]), static_cast<int> (c) + 1);
                        box.setSelectedId (static_cast<int> (std::lround (effect.getParam (p))) + 1, juce::dontSendNotification);
                        box.setTooltip (fxText (info.name));
                        ui::setHelp (box, controlHelp);
                        box.onChange = [this, p, &box]
                        {
                            // «Archivo propio» sin archivo: se pide, y la lista vuelve donde estaba si se cancela
                            if (&box == fileBox && box.getSelectedId() == box.getNumItems() && slot.getFile().isEmpty())
                            {
                                sync();
                                owner.chooseFile (keep);
                                return;
                            }
                            owner.moveParam (slot, p, static_cast<float> (box.getSelectedId() - 1));
                        };
                        if (p == 0 && slot.usesFile())
                        {
                            fileBox = &box;
                            firstColumnExtra = 64;            // sitio para el nombre de la sala o del archivo
                        }
                        addAndMakeVisible (box);
                    }
                    else if (info.toggle)
                    {
                        control->toggle = std::make_unique<juce::ToggleButton>();
                        control->toggle->setToggleState (effect.getParam (p) >= 0.5f, juce::dontSendNotification);
                        ui::setHelp (*control->toggle, controlHelp);
                        control->toggle->onClick = [this, p, t = control->toggle.get()] { owner.moveParam (slot, p, t->getToggleState() ? 1.0f : 0.0f); };
                        addAndMakeVisible (*control->toggle);
                    }
                    else
                    {
                        auto knob = std::make_unique<Knob>();
                        knob->onType = [this, p, info, kp = knob.get(), name = fxText (info.name)]
                        {
                            owner.showKnobMenu (slot, p, [info, safe = juce::Component::SafePointer<Knob> (kp), name]
                            {
                                if (safe != nullptr)
                                    askForValue (*safe, info, name);
                            });
                        };
                        control->knob = std::move (knob);
                        auto& k = *control->knob;
                        k.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
                        k.setRange (info.min, info.max, 0.0);
                        if (juce::String (info.unit) == "Hz" || juce::String (info.unit) == "ms")
                        {
                            // Escala logarítmica; si empieza en 0 (velocidad del afinador), el centro queda en el 15 %
                            const double mid = info.min > 0.0f ? std::sqrt (static_cast<double> (info.min) * info.max)
                                                               : info.min + 0.15 * (info.max - info.min);
                            k.setSkewFactorFromMidPoint (mid);
                        }
                        k.setValue (effect.getParam (p), juce::dontSendNotification);
                        k.setDoubleClickReturnValue (true, info.defaultValue);
                        k.textFromValueFunction = [info] (double v) { return formatValue (info, v); };
                        k.setPopupDisplayEnabled (true, true, this);
                        k.setTooltip (fxText (info.name) + u (" (doble clic: valor inicial; botón derecho: escribirlo o automatizarlo)"));
                        ui::setHelp (k, controlHelp + u ("\nArrastra arriba o abajo para girarlo (con Ctrl, muy despacio); doble clic lo devuelve a su valor inicial; botón derecho, para escribir el valor exacto o automatizarlo."));
                        k.onDragStart = [this, p] { owner.beginGesture (slot, p); };
                        k.onDragEnd = [this, p] { owner.endGesture (slot, p); };
                        k.onValueChange = [this, p, &k] { owner.moveParam (slot, p, static_cast<float> (k.getValue())); };
                        addAndMakeVisible (k);
                    }
                    if (control->choice != nullptr)
                        column = 92;   // los desplegables necesitan más sitio que una rueda
                    control->param = p;
                    controls.push_back (std::move (control));
                }

                if (auto* clipper = dynamic_cast<dsp::fx::Clipper*> (&effect))
                    addMeter (u ("Recorte"), u ("Recorte (Recortador)\nCuántos dB está quitando a los picos en este momento. Hasta 2 o 3 dB no se suele notar."),
                              std::make_unique<ReductionMeter> ([clipper] { return clipper->consumeReductionDb(); }, 12.0f, slot));
                if (auto* utility = dynamic_cast<dsp::fx::Utility*> (&effect))
                    addMeter (u ("Correlación"), u ("Correlación (Utilidad de canal)\nCuánto se parecen los dos lados: +1 es mono, cerca de 0 muy abierto y, por debajo de 0 (en rojo), parte del sonido se pierde al escucharlo en mono."),
                              std::make_unique<CorrelationMeter> (*utility, slot));

                // Respuesta al impulso propia
                if (slot.usesFile())
                {
                    fileButton.setTooltip (u ("Abre una respuesta al impulso (IR) tuya: WAV, AIFF, FLAC u OGG"));
                    fileButton.onClick = [this] { owner.chooseFile (keep); };
                    fileButton.setWantsKeyboardFocus (false);
                    addAndMakeVisible (fileButton);
                    refreshFile();
                }

                // EQ paramétrico: ventana con la curva y el espectro
                if (auto* peq = dynamic_cast<dsp::fx::ParametricEq*> (&effect))
                {
                    curveButton.setTooltip (u ("Abre la curva del ecualizador con el espectro de lo que suena"));
                    curveButton.onClick = [this, peq] { openCurve (*peq); };
                    curveButton.setWantsKeyboardFocus (false);
                    addAndMakeVisible (curveButton);
                }
            }
            else if (const auto* missing = dynamic_cast<const fx::MissingPluginSlot*> (&slot))
            {
                colour = juce::Colour (0xff5a3a34);
                const bool loading = missing->getError().isEmpty();
                ui::setHelp (*this, slot.getName() + u ("\nPlugin que no está disponible en este equipo. El sonido pasa sin cambios y sus ajustes se conservan "
                                                         "en el proyecto: instálalo, búscalo en Instrumentos y vuelve a abrir el proyecto. X: quitarlo del todo.")
                                         + (loading ? juce::String() : "\n" + missing->getError()));
                missingLabel.setText (loading ? u ("Cargando...") : u ("No disponible\n(se conserva)"), juce::dontSendNotification);
                missingLabel.setFont (ui::makeFont (12.5f));
                missingLabel.setJustificationType (juce::Justification::centred);
                missingLabel.setColour (juce::Label::textColourId, ui::Colours::text);
                missingLabel.setInterceptsMouseClicks (false, false);
                addAndMakeVisible (missingLabel);
            }
            else
            {
                colour = juce::Colour (0xff4a4f55);
                ui::setHelp (*this, slot.getName() + u ("\nPlugin VST3 de efecto. «Interfaz» abre su ventana para ajustarlo.\n"
                                                         "Conmutador de abajo: encender o apagar. Flechas, o arrastrarlo: mover el pedal en la cadena; en otra pista, copiarlo. X: quitarlo."));
                editorButton.onClick = [this] { openEditor(); };
                addAndMakeVisible (editorButton);
                if (slot.acceptsKey())
                    addKeyControls (nullptr);
            }

            for (auto* b : { &leftButton, &rightButton, &removeButton })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            leftButton.setTooltip (u ("Mover a la izquierda (antes en la cadena)"));
            rightButton.setTooltip (u ("Mover a la derecha (después en la cadena)"));
            removeButton.setTooltip (u ("Quitar el pedal"));
            leftButton.onClick = [this] { owner.movePedal (index, index - 1); };
            rightButton.onClick = [this] { owner.movePedal (index, index + 1); };
            removeButton.onClick = [this] { owner.removePedal (index); };
        }

        ~Pedal() override
        {
            window.reset();   // el editor se destruye antes que el plugin
            curveWindow.reset();
        }

        int preferredWidth() const
        {
            if (controls.empty())
                return 150;
            const int columns = (static_cast<int> (controls.size()) + 1) / 2;
            return std::max (150, columns * column + firstColumnExtra + 24);
        }

        void paint (juce::Graphics& g) override
        {
            const auto body = getLocalBounds().toFloat().reduced (3.0f);
            juce::Path shape;
            shape.addRoundedRectangle (body, 9.0f);
            juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 10, { 0, 3 }).drawForPath (g, shape);

            const bool on = ! slot.isBypassed();
            const auto base = on ? colour : colour.withSaturation (colour.getSaturation() * 0.35f).darker (0.3f);
            g.setGradientFill (juce::ColourGradient (base.brighter (0.25f), body.getX(), body.getY(),
                                                     base.darker (0.45f), body.getX(), body.getBottom(), false));
            g.fillPath (shape);
            g.setColour (ui::Colours::brassDark);
            g.strokePath (shape, juce::PathStrokeType (1.4f));

            // Tornillos
            for (auto p : { body.getTopLeft() + juce::Point<float> (9, 9), body.getTopRight() + juce::Point<float> (-9, 9),
                            body.getBottomLeft() + juce::Point<float> (9, -9), body.getBottomRight() + juce::Point<float> (-9, -9) })
                ui::drawRivet (g, p, 3.0f);

            // Nombre
            g.setColour (ui::Colours::text);
            g.setFont (ui::makeFont (14.0f, true));
            g.drawFittedText (slot.getName(), body.toNearestInt().withTrimmedTop (4).removeFromTop (titleHeight).reduced (30, 0),
                              juce::Justification::centred, 1, 0.6f);

            // Conmutador de pie y piloto
            ui::drawLamp (g, ledArea(), on ? ui::Colours::bad : ui::Colours::bad.darker (0.8f), on ? 1.0f : 0.1f);
            const auto sw = switchArea();
            ui::drawBrassRing (g, sw, 3.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8dadc), sw.getX(), sw.getY(),
                                                     juce::Colour (0xff6e7276), sw.getRight(), sw.getBottom(), false));
            g.fillEllipse (sw.reduced (3.0f));
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (10, 8);
            area.removeFromTop (titleHeight);
            area.removeFromBottom (footHeight);

            // Botones de orden junto al conmutador
            const auto sw = switchArea().toNearestInt();
            leftButton.setBounds (sw.getX() - 34, sw.getCentreY() - 12, 26, 24);
            rightButton.setBounds (sw.getRight() + 8, sw.getCentreY() - 12, 26, 24);
            removeButton.setBounds (getWidth() - 34, 8, 24, 22);
            if (fileButton.isVisible())
                fileButton.setBounds (getWidth() - 34 - 68, 7, 64, 24);
            if (curveButton.isVisible())
                curveButton.setBounds (getWidth() - 34 - 84, 7, 80, 24);

            if (controls.empty())
            {
                editorButton.setBounds (area.withSizeKeepingCentre (std::min (area.getWidth(), 120), 30));
                missingLabel.setBounds (area.withSizeKeepingCentre (area.getWidth(), std::min (area.getHeight(), 44)));
                return;
            }

            const int columns = (static_cast<int> (controls.size()) + 1) / 2;
            const int rowHeight = area.getHeight() / 2;
            if (editorButton.isVisible())       // un plugin con sidechain: la pista que manda y, debajo, su ventana
                editorButton.setBounds (area.withTrimmedTop (rowHeight).withSizeKeepingCentre (std::min (area.getWidth(), 120), 30));
            const int knob = juce::jlimit (26, knobSize, rowHeight - 14);
            const int startX = area.getX() + (area.getWidth() - columns * column - firstColumnExtra) / 2;

            for (size_t c = 0; c < controls.size(); ++c)
            {
                const int col = static_cast<int> (c) / 2;
                const int row = static_cast<int> (c) % 2;
                juce::Rectangle<int> cell (startX + col * column + (col > 0 ? firstColumnExtra : 0), area.getY() + row * rowHeight,
                                           column + (col == 0 ? firstColumnExtra : 0), rowHeight);
                auto& control = *controls[c];
                control.label.setBounds (cell.removeFromBottom (14));
                if (control.choice != nullptr)
                    control.choice->setBounds (cell.withSizeKeepingCentre (cell.getWidth() - 4, 24));
                else if (control.knob != nullptr)
                    control.knob->setBounds (cell.withSizeKeepingCentre (knob, knob));
                else if (control.toggle != nullptr)
                    control.toggle->setBounds (cell.withSizeKeepingCentre (30, 24));
                else if (control.meter != nullptr)
                    control.meter->setBounds (cell.withSizeKeepingCentre (cell.getWidth() - 10, 30));
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            // Desde la carcasa: a otro sitio de la cadena, o a otra pista
            if (e.getDistanceFromDragStart() > 7 && e.eventComponent == this && ! owner.isLocked())
                owner.dragPedal (*this, slot);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (switchArea().expanded (4.0f).contains (e.position) && ! e.mouseWasDraggedSinceMouseDown())
            {
                if (owner.isLocked())
                    return;
                owner.beforeChange (u ("Encender o apagar un pedal"));
                slot.setBypassed (! slot.isBypassed());
                owner.chainChanged();
                repaint();
            }
        }

        /** Pone los mandos donde están de verdad: los mueven la automatización, deshacer o la ventana de la curva. */
        void sync()
        {
            auto* builtin = dynamic_cast<fx::BuiltinSlot*> (&slot);
            if (shownBypass != slot.isBypassed())
            {
                shownBypass = slot.isBypassed();
                repaint();
            }
            refreshKeySelection();
            if (builtin == nullptr)
                return;
            auto& effect = builtin->getEffect();
            for (auto& control : controls)
            {
                if (control->param < 0)
                    continue;
                const float v = effect.getParam (control->param);
                if (control->knob != nullptr && ! control->knob->isMouseButtonDown())
                    control->knob->setValue (v, juce::dontSendNotification);
                else if (control->choice != nullptr && ! control->choice->isPopupActive())
                    control->choice->setSelectedId (static_cast<int> (std::lround (v)) + 1, juce::dontSendNotification);
                else if (control->toggle != nullptr)
                    control->toggle->setToggleState (v >= 0.5f, juce::dontSendNotification);

                const bool automated = ! owner.isExternal() && owner.studio.isAutomated (owner.engineTrack(), owner.automationId (slot, control->param));
                if (automated != control->automated)
                {
                    control->automated = automated;       // con una curva detrás, su nombre va en ámbar
                    control->label.setColour (juce::Label::textColourId, automated ? ui::Colours::amber : ui::Colours::text);
                }
            }
            if (fileBox != nullptr && shownFile != slot.getFile())
                refreshFile();
        }

        void setIndex (int i, int count)
        {
            index = i;
            leftButton.setEnabled (i > 0);
            rightButton.setEnabled (i < count - 1);
        }

        /** Pone al día la lista de pistas del sidechain (se añadió, quitó o renombró alguna). */
        void refreshKeySources()
        {
            if (keyBox == nullptr)
                return;
            auto& box = *keyBox;
            box.clear (juce::dontSendNotification);
            if (owner.isExternal() || owner.isShowingMaster())
            {
                box.addItem (u ("Su propia señal"), ownKeyItem);
                box.setSelectedId (ownKeyItem, juce::dontSendNotification);
                box.setEnabled (false);
                return;
            }
            const auto& studio = owner.studio;
            box.addItem (u ("Elige la pista..."), noKeyItem);
            for (int i = 0; i < studio.getNumTracks(); ++i)
            {
                if (i == owner.trackIndex)
                    continue;
                const auto& t = studio.getTrack (i);
                box.addItem (juce::String (i + 1) + ". " + t.name, firstTrackItem + t.id);
                // Una pista que ya sigue a esta no puede mandar en ella
                box.setItemEnabled (firstTrackItem + t.id, ! studio.sidechainWouldLoop (owner.trackIndex, t.id));
            }
            box.addSeparator();
            box.addItem (u ("Esta misma pista"), ownKeyItem);

            refreshKeySelection();
        }

        void refreshKeySelection()
        {
            if (keyBox == nullptr || owner.isExternal() || owner.isShowingMaster() || keyBox->isPopupActive())
                return;
            const auto& studio = owner.studio;
            const int key = slot.getKeyTrack();
            keyBox->setSelectedId (key == fx::ChainSlot::ownKeyTrack ? ownKeyItem
                               : key > 0 && studio.trackIndexForId (key) >= 0 ? firstTrackItem + key : noKeyItem,
                               juce::dontSendNotification);
        }

        void closeEditor() { window.reset(); curveWindow.reset(); }

    private:
        int column = knobColumn;
        bool shownBypass = false;
        int firstColumnExtra = 0;       // la primera columna es más ancha si lleva nombres de pistas

        /** La última opción de la lista lleva el nombre del archivo; si falta, se avisa. */
        void refreshFile()
        {
            shownFile = slot.getFile();
            const int selected = fileBox->getSelectedId();        // antes de cambiar el texto: después no coincide y da 0
            const auto name = shownFile.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
            const bool missing = slot.getFileError().isNotEmpty();
            fileBox->changeItemText (fileBox->getNumItems(), name.isEmpty() ? u ("Archivo propio") : (missing ? u ("Falta: ") : juce::String()) + name);
            fileBox->setSelectedId (0, juce::dontSendNotification);          // para que vuelva a escribir el nombre
            fileBox->setSelectedId (selected, juce::dontSendNotification);
            fileBox->setTooltip (missing ? slot.getFileError() + "\n" + shownFile : shownFile);
        }

        struct Control
        {
            std::unique_ptr<juce::ComboBox> choice;
            std::unique_ptr<juce::Slider> knob;
            std::unique_ptr<juce::ToggleButton> toggle;
            std::unique_ptr<juce::Component> meter;
            juce::Label label;
            int param = -1;
            bool automated = false;
        };

        void addLabel (Control& control, const juce::String& text, const juce::String& help)
        {
            control.label.setText (text, juce::dontSendNotification);
            control.label.setFont (ui::makeFont (11.5f));
            control.label.setJustificationType (juce::Justification::centred);
            control.label.setColour (juce::Label::textColourId, ui::Colours::text);
            control.label.setMinimumHorizontalScale (0.6f);
            ui::setHelp (control.label, help);
            addAndMakeVisible (control.label);
        }

        /** Un hueco más de la carcasa con un medidor (no es un mando). */
        void addMeter (const juce::String& text, const juce::String& help, std::unique_ptr<juce::Component> meter)
        {
            auto control = std::make_unique<Control>();
            addLabel (*control, text, help);
            control->meter = std::move (meter);
            ui::setHelp (*control->meter, help);
            addAndMakeVisible (*control->meter);
            controls.push_back (std::move (control));
        }

        /** Los dos primeros huecos del sidechain: qué pista manda y cuánto está bajando (de un plugin, solo la pista). */
        void addKeyControls (dsp::fx::SidechainCompressor* effect)
        {
            firstColumnExtra = 84;
            auto source = std::make_unique<Control>();
            const auto sourceHelp = u ("Pista que manda (Sidechain)\nLa pista a la que sigue el pedal: cuando ella suena, esta baja. Normalmente el bombo, la batería o la voz. "
                                       "Se escucha después de sus pedales y antes de su volumen: aunque esté en silencio, sigue mandando.");
            addLabel (*source, u ("Pista que manda"), sourceHelp);
            source->choice = std::make_unique<juce::ComboBox>();
            keyBox = source->choice.get();
            ui::setHelp (*keyBox, sourceHelp);
            keyBox->onChange = [this]
            {
                const int id = keyBox->getSelectedId();
                if (id == 0)
                    return;
                owner.beforeChange (u ("Cambiar la pista que manda"));
                slot.setKeyTrack (id == noKeyItem ? fx::ChainSlot::noKeyTrack : id == ownKeyItem ? fx::ChainSlot::ownKeyTrack : id - firstTrackItem);
                owner.chainChanged();
            };
            addAndMakeVisible (*keyBox);
            controls.push_back (std::move (source));

            if (effect != nullptr)
                addMeter (u ("Reducción"), u ("Reducción (Sidechain)\nCuántos dB está bajando la pista en este momento. Si no se mueve: elige la pista que manda o baja el umbral."),
                      std::make_unique<ReductionMeter> ([effect] { return effect->currentReductionDb(); }, 24.0f, slot));

            refreshKeySources();
        }

        juce::Rectangle<float> switchArea() const
        {
            return juce::Rectangle<float> (32.0f, 32.0f).withCentre ({ getWidth() * 0.5f, getHeight() - 8.0f - footHeight * 0.5f });
        }

        juce::Rectangle<float> ledArea() const
        {
            return juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ 22.0f, 8.0f + titleHeight * 0.5f });
        }

        void openEditor()
        {
            auto* pluginSlot = dynamic_cast<fx::PluginSlot*> (&slot);
            if (pluginSlot == nullptr)
                return;

            if (window != nullptr)
            {
                window->toFront (true);
                return;
            }

            auto& plugin = pluginSlot->getPlugin();
            juce::AudioProcessorEditor* editor = plugin.hasEditor() ? plugin.createEditorAndMakeActive() : nullptr;
            if (editor == nullptr)
                editor = new juce::GenericAudioProcessorEditor (plugin);

            window = std::make_unique<PluginWindow> (editor, slot.getName(), [this]
            {
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Pedal> (this)]
                {
                    if (safe != nullptr)
                        safe->window.reset();
                });
            });
            owner.chainChanged();   // el usuario puede cambiar el estado desde el editor
        }

        void openCurve (dsp::fx::ParametricEq& eq)
        {
            if (curveWindow != nullptr)
            {
                curveWindow->toFront (true);
                return;
            }
            curveWindow = std::make_unique<CurveWindow> (eq, slot.getName(),
                [safe = juce::Component::SafePointer<Pedal> (this)] (int param, float value)
                {
                    if (safe == nullptr)
                        return;
                    auto& p = *safe;
                    if (p.owner.studio.isAutomationWrite() && std::find (p.curveParams.begin(), p.curveParams.end(), param) == p.curveParams.end())
                    {
                        p.curveParams.push_back (param);
                        p.owner.beginGesture (p.slot, param);
                    }
                    // Un arrastre mueve frecuencia y ganancia a la vez: un solo paso de deshacer
                    p.owner.moveParam (p.slot, param, value, "curve:" + juce::String (p.slot.getUid()) + ":");
                },
                [safe = juce::Component::SafePointer<Pedal> (this)]
                {
                    if (safe == nullptr)
                        return;
                    for (const int param : std::exchange (safe->curveParams, {}))
                        safe->owner.endGesture (safe->slot, param);
                },
                [safe = juce::Component::SafePointer<Pedal> (this)] (int param)
                {
                    // La curva cambió un parámetro: se refleja en su mando del pedal
                    if (safe == nullptr || ! juce::isPositiveAndBelow (param, static_cast<int> (safe->controls.size())))
                        return;
                    auto& c = *safe->controls[static_cast<size_t> (param)];
                    auto* builtin = dynamic_cast<fx::BuiltinSlot*> (&safe->slot);
                    if (builtin == nullptr)
                        return;
                    const float v = builtin->getEffect().getParam (param);
                    if (c.knob != nullptr)
                        c.knob->setValue (v, juce::dontSendNotification);
                    else if (c.choice != nullptr)
                        c.choice->setSelectedId (static_cast<int> (std::lround (v)) + 1, juce::dontSendNotification);
                    safe->owner.chainChanged();
                },
                [safe = juce::Component::SafePointer<Pedal> (this)]
                {
                    juce::MessageManager::callAsync ([safe]
                    {
                        if (safe != nullptr)
                            safe->curveWindow.reset();
                    });
                });
        }

        PedalboardComponent& owner;
        std::shared_ptr<fx::ChainSlot> keep;         // vivo mientras se dibuje, aunque deshacer lo saque de la cadena
        fx::ChainSlot& slot;
        std::vector<int> curveParams;                // mandos que se están moviendo desde la curva
        int index;
        juce::Colour colour;
        std::vector<std::unique_ptr<Control>> controls;
        juce::ComboBox* fileBox = nullptr;           // el que elige la respuesta al impulso (dentro de controls)
        juce::String shownFile;
        juce::ComboBox* keyBox = nullptr;            // el del sidechain (dentro de controls)
        static constexpr int noKeyItem = 1, ownKeyItem = 2, firstTrackItem = 10;
        juce::Label missingLabel;                    // plugin que no está
        ui::IconTextButton editorButton { "Interfaz", ui::Icon::window };
        ui::IconTextButton leftButton { {}, ui::Icon::chevronLeft };
        ui::IconTextButton rightButton { {}, ui::Icon::chevronRight };
        ui::IconTextButton removeButton { {}, ui::Icon::remove };
        ui::IconTextButton curveButton { "Curva", ui::Icon::sliders };
        juce::TextButton fileButton { u ("Abrir...") };
        std::unique_ptr<PluginWindow> window;
        std::unique_ptr<CurveWindow> curveWindow;
    };

    // =====================================================================================
    PedalboardComponent::PedalboardComponent (studio::StudioEngine& s, library::LibraryManager& lib)
        : studio (s), libraryManager (lib)
    {
        ui::styleSectionHeader (title, u ("PEDALERA"));
        addAndMakeVisible (title);

        hint.setFont (ui::makeFont (13.0f));
        hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        hint.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (hint);

        collapseButton.setWantsKeyboardFocus (false);
        collapseButton.onClick = [this] { setCollapsed (! collapsed); if (onCollapseChanged) onCollapseChanged (collapsed); };
        addAndMakeVisible (collapseButton);
        setCollapsed (false);

        addButton.setTooltip (u ("Añadir un pedal al final de la cadena"));
        addButton.onClick = [this] { showAddMenu(); };
        presetButton.setTooltip (u ("Cargar o guardar una pedalera completa"));
        presetButton.onClick = [this] { showPresetMenu(); };
        voiceButton.setButtonText (u ("Voz fácil"));
        voiceButton.setTooltip (u ("Mejorar la voz en tres pasos: estilo, tonalidad y cuánto se nota la afinación"));
        voiceButton.onClick = [this] { openVoiceAssistant(); };
        ui::setPrimary (addButton);
        addAndMakeVisible (addButton);
        addAndMakeVisible (presetButton);
        addAndMakeVisible (voiceButton);

        viewport.setViewedComponent (&strip, false);
        viewport.setScrollBarsShown (false, true);
        addAndMakeVisible (viewport);

        studio.addChangeListener (this);
        setTrack (-1);
        startTimerHz (20);
    }

    PedalboardComponent::~PedalboardComponent()
    {
        *alive = false;
        studio.removeChangeListener (this);
        detach();
    }

    void PedalboardComponent::setCollapsed (bool c)
    {
        collapsed = c;
        collapseButton.setIcon (collapsed ? ui::Icon::chevronRight : ui::Icon::chevronLeft);
        collapseButton.setTooltip (collapsed ? u ("Mostrar la pedalera") : u ("Ocultar la pedalera"));
        resized();
        repaint();
    }

    juce::File PedalboardComponent::userPresetFolder()
    {
        return amt::folders::root().getChildFile ("Presets");
    }

    void PedalboardComponent::detach()
    {
        pedals.clear();
        displayed.clear();
        chain = nullptr;
        trackIndex = -1;
    }

    void PedalboardComponent::chainChanged()
    {
        if (isExternal())
        {
            if (external.changed)
                external.changed();
        }
        else
        {
            studio.markDirty();
        }
    }

    bool PedalboardComponent::isLocked() const
    {
        return ! isExternal() && juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) && studio.getTrack (trackIndex).isFrozen();
    }

    void PedalboardComponent::timerCallback()
    {
        if (! isShowing() || chain == nullptr)
            return;
        for (auto& p : pedals)
            p->sync();
    }

    void PedalboardComponent::beforeChange (const juce::String& description)
    {
        if (! isExternal())
            studio.beginMixerChange ({}, description);
        else if (external.beforeChange)
            external.beforeChange ({}, description);
    }

    void PedalboardComponent::chooseFile (std::shared_ptr<fx::ChainSlot> slot)
    {
        if (isLocked())
            return;
        auto folder = fileFromPath (slot->getFile()).getParentDirectory();
        if (! folder.isDirectory())
            folder = lastFileFolder.isDirectory() ? lastFileFolder : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        fileChooser = std::make_unique<juce::FileChooser> (u ("Respuesta al impulso (IR)"), folder, fx::impulsePatterns());
        std::weak_ptr<bool> weak = alive;
        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak, slot] (const juce::FileChooser& fc)
            {
                const auto file = fc.getResult();
                if (weak.lock() == nullptr || file == juce::File())
                    return;
                bool exists = false;                    // el pedal puede haberse quitado mientras
                for (int i = 0; chain != nullptr && i < chain->size(); ++i)
                    exists = exists || chain->getSlot (i) == slot.get();
                if (! exists || isLocked())
                    return;
                lastFileFolder = file.getParentDirectory();
                juce::String error;
                const auto impulse = fx::loadImpulse (file, error);      // se queda leído: setFile no lo lee otra vez
                if (impulse == nullptr)
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, slot->getName(), error);
                    return;
                }
                beforeChange (u ("Abrir una respuesta al impulso"));
                slot->setFile (file.getFullPathName());
                if (const auto params = slot->getAutomatableParams(); ! params.empty())
                    slot->setAutomatable (0, params.front().max);       // «Archivo propio», la última
                chainChanged();
                for (auto& p : pedals)
                    p->sync();
            });
    }

    void PedalboardComponent::structureChanged()
    {
        if (isExternal() && external.structureChanged)
        {
            external.structureChanged();
            return;
        }
        if (! isExternal())
            studio.chainStructureChanged (engineTrack());
        chainChanged();
    }

    studio::AutomationId PedalboardComponent::automationId (const fx::ChainSlot& slot, int param) const
    {
        const auto* builtin = dynamic_cast<const fx::BuiltinSlot*> (&slot);
        const auto id = builtin != nullptr ? const_cast<fx::BuiltinSlot*> (builtin)->getEffect().descriptor().params[static_cast<size_t> (param)].id : "";
        return { studio::AutomationTarget::pedal, slot.getUid(), id };
    }

    void PedalboardComponent::moveParam (fx::ChainSlot& slot, int param, float value, const juce::String& undoKey)
    {
        if (isExternal())
        {
            if (external.beforeChange)
                external.beforeChange (undoKey.isNotEmpty() ? undoKey : juce::String (slot.getUid()) + ":" + juce::String (param), u ("Mover ") + slot.getName());
            slot.setAutomatable (param, value);
        }
        else
            studio.moveControl (engineTrack(), automationId (slot, param), value, undoKey);
        chainChanged();
    }

    void PedalboardComponent::beginGesture (fx::ChainSlot& slot, int param)
    {
        if (! isExternal())
            studio.beginControlGesture (engineTrack(), automationId (slot, param));
    }

    void PedalboardComponent::endGesture (fx::ChainSlot& slot, int param)
    {
        if (! isExternal())
            studio.endControlGesture (engineTrack(), automationId (slot, param));
    }

    void PedalboardComponent::showKnobMenu (fx::ChainSlot& slot, int param, std::function<void()> typeValue)
    {
        if (isExternal())
        {
            typeValue();                    // en el editor de audio no hay automatización
            return;
        }
        const auto id = automationId (slot, param);
        const int track = engineTrack();
        juce::PopupMenu m;
        const bool curve = studio.findAutomation (track, id) != nullptr;
        m.addItem (1, u ("Escribir el valor..."), ! studio.isAutomated (track, id) || studio.isAutomationWrite());
        m.addItem (2, u ("Automatizar: ver y dibujar su curva"), onShowAutomation != nullptr);
        m.addItem (3, u ("Borrar su automatización"), curve);
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options(), [this, weak, id, track, typeValue] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            if (r == 1)
                typeValue();
            else if (r == 2 && onShowAutomation)
                onShowAutomation (track, id);
            else if (r == 3)
                studio.setAutomationPoints (track, id, {}, u ("Borrar la curva de automatización"));
        });
    }

    void PedalboardComponent::setExternal (External e)
    {
        detach();
        external = std::move (e);
        chain = external.chain;
        ui::styleSectionHeader (title, u ("EFECTOS"));
        addButton.setEnabled (chain != nullptr);
        presetButton.setEnabled (chain != nullptr);
        voiceButton.setEnabled (false);
        resized();
        rebuild();
    }

    void PedalboardComponent::setTrack (int index)
    {
        if (isExternal())
            return;
        
        const auto* previousChain = chain;
        detach();
        if (index == masterTrack && studio.hasProject())
        {
            trackIndex = masterTrack;
            chain = &studio.getMasterChain();
        }
        else if (juce::isPositiveAndBelow (index, studio.getNumTracks()))
        {
            trackIndex = index;
            chain = &studio.getChain (index);
        }

        if (voiceAssistant != nullptr && chain != previousChain)   // era de otra pista (o la pista ya no existe)
            if (auto* dw = voiceAssistant->findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);
        rebuild();
    }

    bool PedalboardComponent::displayedMatchesChain() const
    {
        if (shownLocked != isLocked())
            return false;
        if (chain == nullptr)
            return displayed.empty();
        if (static_cast<int> (displayed.size()) != chain->size())
            return false;
        for (int i = 0; i < chain->size(); ++i)
            if (displayed[static_cast<size_t> (i)] != chain->getSlot (i))
                return false;
        return true;
    }

    juce::String PedalboardComponent::targetName() const
    {
        if (isExternal())
            return external.description;
        if (trackIndex == masterTrack)
            return u ("Máster: toda la mezcla");
        return juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) 
                 ? (studio.getTrack (trackIndex).isBus() ? u ("Bus: ") : u ("Pista: ")) + studio.getTrack (trackIndex).name
                       + (isLocked() ? u ("  ·  congelada: descongélala (menú de la pista) para tocar sus pedales") : juce::String())
                 : juce::String();
    }

    void PedalboardComponent::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        if (isExternal())
            return;
        if (trackIndex == masterTrack)
        {
            if (! studio.hasProject())
                setTrack (-1);
            else if (! displayedMatchesChain())
                rebuild();
            return;
        }
        // La pista pudo cambiar de posición o desaparecer
        if (chain != nullptr && (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks())
                                 || &studio.getChain (trackIndex) != chain))
        {
            int found = -1;
            for (int i = 0; i < studio.getNumTracks(); ++i)
                if (&studio.getChain (i) == chain)
                    found = i;
            setTrack (found);
            return;
        }

        if (! displayedMatchesChain())
            rebuild();
        else if (chain != nullptr)
        {
            hint.setText (targetName(), juce::dontSendNotification);
            for (auto& p : pedals)
                p->refreshKeySources();
        }
    }

    void PedalboardComponent::rebuild()
    {
        pedals.clear();
        displayed.clear();
        shownLocked = isLocked();
        strip.setEnabled (! shownLocked);
        strip.setAlpha (shownLocked ? 0.45f : 1.0f);
        if (! isExternal())
        {
            const bool open = chain != nullptr && ! shownLocked;
            addButton.setEnabled (open);
            presetButton.setEnabled (open);
            voiceButton.setEnabled (open && trackIndex != masterTrack);
        }

        if (chain == nullptr)
        {
            hint.setText (u ("Elige una pista (botón FX) para ver y editar sus efectos."), juce::dontSendNotification);
            resized();
            repaint();
            return;
        }

        hint.setText (targetName()
                      + (chain->size() == 0 ? (trackIndex == masterTrack && ! isExternal() ? u ("  ·  sin efectos: elige un preset de «Máster» (termina con el limitador)")
                                                                       : u ("  ·  sin efectos: pulsa \"Pedal\" o elige un preset"))
                                            : juce::String()),
                      juce::dontSendNotification);

        for (int i = 0; i < chain->size(); ++i)
        {
            auto* slot = chain->getSlot (i);
            auto pedal = std::make_unique<Pedal> (*this, chain->getSharedSlot (i), i);
            pedal->setIndex (i, chain->size());
            strip.addAndMakeVisible (*pedal);
            displayed.push_back (slot);
            pedals.push_back (std::move (pedal));
        }
        resized();
        repaint();
    }

    void PedalboardComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().toFloat(), true, 10.0f);
        if (! collapsed)
            ui::drawRecess (g, viewport.getBounds().toFloat().expanded (4.0f), 8.0f);
    }

    void PedalboardComponent::resized()
    {
        auto area = getLocalBounds().reduced (12, 8);
        auto header = area.removeFromTop (28);
        collapseButton.setVisible (collapsible && ! isExternal());
        if (collapseButton.isVisible())
        {
            collapseButton.setBounds (header.removeFromLeft (30).reduced (0, 2));
            header.removeFromLeft (6);
        }
        title.setBounds (header.removeFromLeft (100));
        presetButton.setBounds (header.removeFromRight (120).reduced (2, 0));
        header.removeFromRight (6);
        voiceButton.setBounds (header.removeFromRight (130).reduced (2, 0));
        header.removeFromRight (6);
        addButton.setBounds (header.removeFromRight (110).reduced (2, 0));
        hint.setBounds (header.reduced (8, 0));

        const bool open = ! collapsed;
        viewport.setVisible (open);
        addButton.setVisible (open);
        presetButton.setVisible (open);
        voiceButton.setVisible (open && ! isExternal());
        area.removeFromTop (6);
        viewport.setBounds (area.reduced (4));

        int x = 6;
        for (auto& p : pedals)
        {
            const int w = p->preferredWidth();
            p->setBounds (x, 2, w, std::max (150, viewport.getHeight() - viewport.getScrollBarThickness() - 4));
            x += w + 10;
        }
        strip.setSize (std::max (x, viewport.getWidth()), std::max (1, viewport.getHeight() - (x > viewport.getWidth() ? viewport.getScrollBarThickness() : 0)));
    }

    // =====================================================================================
    void PedalboardComponent::showAddMenu()
    {
        if (chain == nullptr)
            return;

        juce::PopupMenu menu;
        std::map<juce::String, juce::PopupMenu> byCategory;
        std::vector<juce::String> order;
        std::vector<juce::String> ids;

        for (const auto& d : dsp::fx::effectCatalog())
        {
            const auto category = fxText (d.category);
            if (byCategory.find (category) == byCategory.end())
                order.push_back (category);
            ids.push_back (d.id);
            byCategory[category].addItem (static_cast<int> (ids.size()), u (d.name));
        }
        for (const auto& c : order)
            menu.addSubMenu (c, byCategory[c]);

        // Plugins VST3 de efecto de la biblioteca
        juce::PopupMenu plugins;
        std::vector<std::pair<juce::String, juce::String>> pluginList;
        for (const auto& e : libraryManager.index().entries())
        {
            if (e.kind != library::EntryKind::pluginEffect)
                continue;
            pluginList.emplace_back (juce::String::fromUTF8 (e.location.c_str()), juce::String::fromUTF8 (e.name.c_str()));
            plugins.addItem (1000 + static_cast<int> (pluginList.size()), pluginList.back().second);
        }
        if (pluginList.empty())
            plugins.addItem (999, u ("No hay plugins de efecto: escanea VST3 en Instrumentos"), false);
        menu.addSeparator();
        menu.addSubMenu (u ("Plugins VST3"), plugins);

        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addButton),
            [this, weak, ids, pluginList] (int result)
            {
                if (weak.lock() == nullptr || result <= 0)
                    return;
                if (result <= static_cast<int> (ids.size()))
                    addBuiltin (ids[static_cast<size_t> (result - 1)]);
                else if (result > 1000 && result <= 1000 + static_cast<int> (pluginList.size()))
                {
                    const auto& p = pluginList[static_cast<size_t> (result - 1001)];
                    addPlugin (p.first, p.second);
                }
            });
    }

    void PedalboardComponent::addBuiltin (const juce::String& id, int at)
    {
        if (chain == nullptr)
            return;
        if (auto slot = fx::createBuiltinSlot (id))
        {
            beforeChange (u ("Añadir pedal: ") + slot->getName());
            chain->insert (at < 0 ? chain->size() : std::min (at, chain->size()), std::move (slot));
            structureChanged();
            rebuild();
        }
    }

    void PedalboardComponent::addPlugin (const juce::String& identifier, const juce::String& name, int at)
    {
        if (chain == nullptr)
            return;

        double sr = isExternal() && external.sampleRate ? external.sampleRate() : studio.getSampleRate();
        if (sr <= 0.0)
            sr = 48000.0;
        auto* target = chain;
        std::weak_ptr<bool> weak = alive;
        hint.setText (u ("Cargando ") + name + "...", juce::dontSendNotification);

        libraryManager.loadEffectPlugin (identifier, sr, std::min (512, studio::StudioEngine::maxChunk),
            [this, weak, target, identifier, name, at] (std::unique_ptr<juce::AudioPluginInstance> plugin, const juce::String& error)
            {
                if (weak.lock() == nullptr)
                    return;
                if (plugin == nullptr)
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, name, error);
                    rebuild();
                    return;
                }

                // ¿Sigue existiendo la cadena? (pista, máster o la cadena externa)
                bool exists = isExternal() ? target == external.chain : (studio.hasProject() && target == &studio.getMasterChain());
                for (int i = 0; ! exists && i < studio.getNumTracks(); ++i)
                    exists = &studio.getChain (i) == target;
                if (! exists)
                    return;
                beforeChange (u ("Añadir pedal: ") + name);
                target->insert (at < 0 ? target->size() : std::min (at, target->size()), std::make_shared<fx::PluginSlot> (std::move (plugin), identifier));
                structureChanged();
                if (target == chain)
                    rebuild();
            });
    }

    // =====================================================================================
    void PedalboardComponent::dragPedal (Pedal& pedal, fx::ChainSlot& slot)
    {
        // La de un archivo o la de una toma no tienen pista a la que referirse: ahí se ordena con las flechas
        auto* container = isExternal() ? nullptr : juce::DragAndDropContainer::findParentDragContainerFor (this);
        if (container == nullptr || container->isDragAndDropActive())
            return;
        const int id = trackIndex == masterTrack ? 0 : juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) ? studio.getTrack (trackIndex).id : -1;
        if (id >= 0)
            container->startDragging (PedalDrag { id, slot.getUid(), slot.getName() }.toVar(), &pedal, dragImage (slot.getName()), true);
    }

    bool PedalboardComponent::isInterestedInDragSource (const SourceDetails& details)
    {
        if (chain == nullptr || collapsed || isLocked() || studio.isExporting())
            return false;
        const auto item = BrowserItem::fromVar (details.description);
        return (item && item->isEffect()) || (! isExternal() && PedalDrag::fromVar (details.description));
    }

    int PedalboardComponent::gapAt (juce::Point<int> local) const
    {
        const int x = strip.getLocalPoint (this, local).x;
        int gap = 0;
        for (const auto& p : pedals)
            gap += x > p->getBounds().getCentreX() ? 1 : 0;
        return gap;
    }

    void PedalboardComponent::itemDragMove (const SourceDetails& details)
    {
        dropGap = gapAt (details.localPosition);
        repaint();
    }

    void PedalboardComponent::itemDragExit (const SourceDetails&)
    {
        dropGap = -1;
        repaint();
    }

    void PedalboardComponent::itemDropped (const SourceDetails& details)
    {
        const int gap = gapAt (details.localPosition);
        dropGap = -1;
        repaint();
        // Al soltar un pedal de aquí se rehacen todos, y el que se arrastra es uno de ellos: después
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PedalboardComponent> (this), what = details.description, gap, target = chain]
        {
            if (safe == nullptr || safe->chain != target || safe->isLocked())
                return;
            if (const auto item = BrowserItem::fromVar (what); item && item->isEffect())
            {
                if (item->kind == BrowserItem::Kind::effect) safe->addBuiltin (item->id, gap);
                else                                         safe->addPlugin (item->id, item->name, gap);
            }
            else if (const auto pedal = PedalDrag::fromVar (what); pedal && ! safe->isExternal())
            {
                auto& st = safe->studio;
                const int from = pedal->trackId == 0 ? studio::StudioEngine::masterIndex : st.trackIndexForId (pedal->trackId);
                if (pedal->trackId == 0 || from >= 0)
                    if (st.dropPedal (from, pedal->uid, safe->engineTrack(), gap))
                        safe->rebuild();
            }
        });
    }

    void PedalboardComponent::paintOverChildren (juce::Graphics& g)
    {
        if (dropGap < 0)
            return;
        const auto view = viewport.getBounds();
        const int inStrip = pedals.empty() ? 6 : dropGap < static_cast<int> (pedals.size()) ? pedals[static_cast<size_t> (dropGap)]->getX() - 5 : pedals.back()->getRight() + 5;
        const int x = juce::jlimit (view.getX(), view.getRight() - 4, getLocalPoint (&strip, juce::Point<int> (inStrip, 0)).x - 2);
        g.setColour (ui::Colours::verdigris);
        g.fillRoundedRectangle (juce::Rectangle<int> (x, view.getY(), 4, view.getHeight()).toFloat(), 2.0f);
        g.drawRoundedRectangle (view.toFloat().expanded (3.0f), 8.0f, 2.0f);
    }

    void PedalboardComponent::removePedal (int index)
    {
        if (chain == nullptr || ! juce::isPositiveAndBelow (index, chain->size()))
            return;
        // Primero se cierran los editores (los componentes de los pedales), luego se quita.
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PedalboardComponent> (this), index, target = chain]
        {
            if (safe == nullptr || safe->chain != target)
                return;
            safe->pedals.clear();
            safe->displayed.clear();
            safe->beforeChange (u ("Quitar pedal"));
            target->remove (index);
            safe->structureChanged();
            safe->rebuild();
        });
    }

    void PedalboardComponent::movePedal (int from, int to)
    {
        if (chain == nullptr || ! juce::isPositiveAndBelow (to, chain->size()))
            return;
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PedalboardComponent> (this), from, to, target = chain]
        {
            if (safe == nullptr || safe->chain != target)
                return;
            safe->beforeChange (u ("Mover pedal"));
            target->move (from, to);
            safe->structureChanged();
            safe->rebuild();
        });
    }

    void PedalboardComponent::applyPreset (const juce::XmlElement& chainXml)
    {
        if (chain == nullptr)
            return;
        const int track = trackIndex;
        pedals.clear();      // cierra editores antes de quitar los pedales
        displayed.clear();
        if (isExternal())
        {
            if (external.loadPreset)
                external.loadPreset (chainXml);
        }
        else if (track == masterTrack)
            studio.loadMasterPreset (chainXml);
        else
            studio.loadChainPreset (track, chainXml);
        rebuild();
    }

    void PedalboardComponent::openVoiceAssistant()
    {
        if (chain == nullptr || trackIndex == masterTrack || isExternal())
            return;
        if (voiceAssistant != nullptr)
        {
            voiceAssistant->toFront (true);
            return;
        }
        auto* assistant = new VoiceAssistant (studio, trackIndex);
        juce::Component::SafePointer<PedalboardComponent> safe (this);
        const auto* target = chain;
        assistant->onApply = [safe, target] (const juce::XmlElement& xml)
        {
            if (safe != nullptr && safe->chain == target)
                safe->applyPreset (xml);
        };
        juce::Component::SafePointer<juce::Component> safeAssistant (assistant);
        assistant->onClose = [safeAssistant]
        {
            if (safeAssistant != nullptr)
                if (auto* dw = safeAssistant->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        voiceAssistant = assistant;
        assistant->apply();   // el estilo marcado suena desde el principio ("Volver a lo de antes" lo deshace)

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (assistant);
        options.dialogTitle = u ("Voz fácil");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.componentToCentreAround = getTopLevelComponent();
        // No modal: se puede reproducir el estudio con el asistente abierto
        if (auto* window = options.create())
        {
            window->setVisible (true);
            window->enterModalState (false, nullptr, true);   // se borra al cerrarse
        }
    }

    void PedalboardComponent::showPresetMenu()
    {
        if (chain == nullptr)
            return;

        juce::PopupMenu menu;
        const auto& factory = dsp::fx::factoryPresets();
        // Categoría -> (apartado -> presets); los apartados (voz) van como submenús
        struct Category
        {
            juce::String name;
            juce::PopupMenu direct;
            std::vector<std::pair<juce::String, juce::PopupMenu>> groups;
        };
        std::vector<Category> categories;
        for (size_t i = 0; i < factory.size(); ++i)
        {
            const auto categoryName = juce::String::fromUTF8 (amt::i18n::tr (factory[i].category).c_str());
            auto it = std::find_if (categories.begin(), categories.end(), [&] (const Category& c) { return c.name == categoryName; });
            if (it == categories.end())
            {
                categories.push_back ({ categoryName, {}, {} });
                it = categories.end() - 1;
            }
            const auto itemName = juce::String::fromUTF8 (amt::i18n::tr (factory[i].name).c_str());
            const auto groupName = juce::String::fromUTF8 (amt::i18n::tr (factory[i].group).c_str());
            if (groupName.isEmpty())
            {
                it->direct.addItem (static_cast<int> (i + 1), itemName);
                continue;
            }
            auto g = std::find_if (it->groups.begin(), it->groups.end(), [&] (const auto& x) { return x.first == groupName; });
            if (g == it->groups.end())
            {
                it->groups.push_back ({ groupName, {} });
                g = it->groups.end() - 1;
            }
            g->second.addItem (static_cast<int> (i + 1), itemName);
        }
        for (auto& c : categories)
        {
            auto sub = c.direct;
            for (auto& [groupName, groupMenu] : c.groups)
                sub.addSubMenu (groupName, groupMenu);
            menu.addSubMenu (c.name, sub);
        }

        auto userFiles = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.xml");
        userFiles.sort();
        juce::PopupMenu user;
        for (int i = 0; i < userFiles.size(); ++i)
            user.addItem (500 + i, userFiles[i].getFileNameWithoutExtension());
        if (userFiles.isEmpty())
            user.addItem (499, u ("(todavía no hay presets guardados)"), false);
        menu.addSeparator();
        menu.addSubMenu (u ("Mis presets"), user);
        menu.addItem (900, u ("Guardar esta pedalera como preset..."), chain->size() > 0);
        menu.addItem (901, u ("Quitar todos los pedales"), chain->size() > 0);

        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton),
            [this, weak, userFiles] (int result)
            {
                if (weak.lock() == nullptr || result <= 0 || chain == nullptr)
                    return;

                const auto& presets = dsp::fx::factoryPresets();
                if (result <= static_cast<int> (presets.size()))
                {
                    applyPreset (*presetToXml (presets[static_cast<size_t> (result - 1)]));
                }
                else if (result >= 500 && result < 500 + userFiles.size())
                {
                    auto xml = juce::XmlDocument::parse (userFiles[result - 500]);
                    if (xml != nullptr && xml->hasTagName ("CHAIN"))
                        applyPreset (*xml);
                    else
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Preset"),
                                                                u ("El archivo del preset no es válido."));
                }
                else if (result == 900)
                {
                    saveUserPreset();
                }
                else if (result == 901)
                {
                    applyPreset (juce::XmlElement ("CHAIN"));
                }
            });
    }

    void PedalboardComponent::saveUserPreset()
    {
        if (chain == nullptr)
            return;

        auto* dialog = new juce::AlertWindow (u ("Guardar preset"), u ("Nombre del preset:"), juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor ("name", isExternal() ? u ("Editor") : trackIndex == masterTrack ? u ("Máster") : studio.getTrack (trackIndex).name);
        dialog->addButton (u ("Guardar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        dialog->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

        std::weak_ptr<bool> weak = alive;
        auto* target = chain;
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, dialog, target] (int result)
        {
            const auto name = juce::File::createLegalFileName (dialog->getTextEditorContents ("name").trim());
            if (weak.lock() == nullptr || result != 1 || target != chain || name.isEmpty())
                return;

            const auto folder = userPresetFolder();
            folder.createDirectory();
            const auto file = folder.getChildFile (name + ".xml");
            if (! chain->savePreset()->writeTo (file))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Preset"),
                                                        u ("No se pudo guardar en ") + file.getFullPathName());
        }), true);
    }
}
