#pragma once

#include "i18n/I18n.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::ui
{
    /**
        Paleta "estudio steampunk": metal oscuro con tono bronce, latón como
        acento principal, ámbar para pantallas y pilotos, y verdín (pátina
        verde azulada) como color de "correcto".
    */
    namespace Colours
    {
        // Fondos y superficies
        inline const juce::Colour background   { 0xff15120f };
        inline const juce::Colour backgroundHi { 0xff1d1915 };   // centro del degradado de fondo
        inline const juce::Colour sidebar      { 0xff0f0d0b };
        inline const juce::Colour panel        { 0xff221c17 };
        inline const juce::Colour panelRaised  { 0xff2e261f };
        inline const juce::Colour recess       { 0xff0e0c0a };   // ranuras y pantallas hundidas
        inline const juce::Colour outline      { 0xff3d3228 };

        // Metales
        inline const juce::Colour brass        { 0xffc9a24b };
        inline const juce::Colour brassLight   { 0xffecd08a };
        inline const juce::Colour brassDark    { 0xff7a5a22 };
        inline const juce::Colour copper       { 0xffc0703f };

        // Luces
        inline const juce::Colour amber        { 0xffffb54a };
        inline const juce::Colour amberDeep    { 0xffff8a1f };
        inline const juce::Colour verdigris    { 0xff4fb3a2 };

        // Texto
        inline const juce::Colour text         { 0xffeee4d2 };
        inline const juce::Colour textDim      { 0xff9e917c };
        inline const juce::Colour textOnBrass  { 0xff1b140c };

        // Estados
        inline const juce::Colour good         { 0xff62c98e };
        inline const juce::Colour warning      { 0xfff0a23a };
        inline const juce::Colour bad          { 0xffe25a42 };

        // Nombres anteriores (compatibilidad con el código de los módulos)
        inline const juce::Colour accent       = brass;
        inline const juce::Colour accentStrong = brassLight;
    }

    // Las alturas son las del tamaño de letra normal: el elegido en Ajustes (ui::scaling) se cuenta aquí.
    /** Texto general (Chakra Petch). bold = seminegrita. */
    juce::Font makeFont (float height, bool bold = false);

    /** Como makeFont(), sin el tamaño de letra elegido en Ajustes: para lo que se imprime (partituras y PDF). */
    juce::Font fixedFont (float height, bool bold = false);

    /** Títulos (Cinzel Decorative). */
    juce::Font titleFont (float height);

    /** Cifras de pantallas y lecturas (Share Tech Mono). */
    juce::Font displayFont (float height);

    /**
        Texto de la interfaz: lo traduce al idioma elegido (i18n::tr) y convierte el UTF-8
        (tildes, eñes, símbolos) en juce::String. juce::String ("...") asume ASCII y no
        traduce, así que todo texto que vea el usuario debe pasar por aquí.
    */
    inline juce::String utf8 (const char* text)
    {
        return juce::String::fromUTF8 (i18n::tr (text));
    }

    /** Lo mismo sin traducir: nombres de archivo, claves y textos que no son de la interfaz. */
    inline juce::String utf8Raw (const char* text)
    {
        return juce::String::fromUTF8 (text);
    }

    /** Marca un botón como acción principal (placa de latón). */
    void setPrimary (juce::Button& button, bool primary = true);
    bool isPrimary (const juce::Button& button);

    /** Estilo común para etiquetas pequeñas encima de los controles. */
    void styleCaption (juce::Label& label, const juce::String& text);
    /** Con un literal: se traduce. */
    inline void styleCaption (juce::Label& label, const char* text) { styleCaption (label, utf8 (text)); }

    /** Estilo para cabeceras de sección dentro de un panel. */
    /** Mayúsculas con las letras del español (á → Á, ñ → Ñ...) sin depender de la configuración regional. */
    juce::String toUpperSpanish (const juce::String& text);
    void styleSectionHeader (juce::Label& label, const juce::String& text);
    inline void styleSectionHeader (juce::Label& label, const char* text) { styleSectionHeader (label, utf8 (text)); }

    class AmtLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        AmtLookAndFeel();

        juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

        /** Igual que el de JUCE, pero los avisos de error quedan en el registro (informes de errores). */
        juce::AlertWindow* createAlertWindow (const juce::String& title, const juce::String& message,
                                              const juce::String& button1, const juce::String& button2, const juce::String& button3,
                                              juce::MessageBoxIconType iconType, int numButtons,
                                              juce::Component* associatedComponent) override;

        // Botones
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                                   bool isMouseOverButton, bool isButtonDown) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool isMouseOverButton, bool isButtonDown) override;
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool isMouseOverButton, bool isButtonDown) override;

        // Listas desplegables
        void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                           int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
        void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area,
                                bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                                bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                                const juce::Drawable* icon, const juce::Colour* textColour) override;
        juce::Font getPopupMenuFont() override;

        // Deslizadores
        void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                               float sliderPos, float minSliderPos, float maxSliderPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        int getSliderThumbRadius (juce::Slider&) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPosProportional,
                               float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
        juce::Label* createSliderTextBox (juce::Slider&) override;

        // Otros
        juce::Font getLabelFont (juce::Label&) override;
        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height,
                            bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                            bool isMouseOver, bool isMouseDown) override;
        int getDefaultScrollbarWidth() override { return 10; }
        void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
        juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                               juce::Rectangle<int> parentArea) override;
        void drawAlertBox (juce::Graphics&, juce::AlertWindow&, const juce::Rectangle<int>& textArea,
                           juce::TextLayout&) override;
        juce::Font getAlertWindowTitleFont() override;
        juce::Font getAlertWindowMessageFont() override;
        juce::Font getAlertWindowFont() override;
    };
}
