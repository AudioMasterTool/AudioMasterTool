#pragma once

#include "i18n/I18n.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace amt::ui
{
    /**
        Ayuda contextual: cada componente puede llevar un texto que explica qué hace.
        Si tiene varias líneas, la primera se muestra como título.
    */
    void setHelp (juce::Component& component, const juce::String& text);
    /** Con un literal: se traduce. */
    inline void setHelp (juce::Component& component, const char* text)
    {
        setHelp (component, juce::String::fromUTF8 (amt::i18n::tr (text)));
    }
    juce::String getHelp (const juce::Component& component);

    /** Ayuda de lo que hay en ese punto: la del componente, su tooltip o la de sus contenedores. */
    juce::String helpFor (juce::Component* component);

    /**
        Cuadro de ayuda que sigue al ratón mientras se mantiene Alt pulsada, o siempre con la
        ayuda fija (F1 la activa y la desactiva; Esc la quita). Es una ventana propia, así que
        también funciona encima de los diálogos del programa.
    */
    class HelpBubble final : public juce::Component,
                             private juce::Timer
    {
    public:
        HelpBubble();
        ~HelpBubble() override;

        void setSticky (bool shouldStick);
        bool isSticky() const noexcept { return sticky; }
        std::function<void (bool)> onStickyChanged;

        /** Muestra la ayuda de target junto a ese punto de la pantalla. Devuelve el texto (vacío = nada que mostrar). */
        juce::String showFor (juce::Component* target, juce::Point<int> screenPosition);
        void hideBubble();
        juce::String getText() const { return text; }

        void paint (juce::Graphics&) override;

    private:
        void timerCallback() override;
        juce::TextLayout makeLayout (float width) const;

        juce::String text;
        juce::Component::SafePointer<juce::Component> lastTarget;
        bool sticky = false;
        bool f1WasDown = false;
        bool escWasDown = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HelpBubble)
    };
}
