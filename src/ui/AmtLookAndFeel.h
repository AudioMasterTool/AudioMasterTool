#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::ui
{
    /** Paleta común de la aplicación. */
    namespace Colours
    {
        inline const juce::Colour background   { 0xff15171c };
        inline const juce::Colour panel        { 0xff1e2128 };
        inline const juce::Colour panelRaised  { 0xff272b34 };
        inline const juce::Colour sidebar      { 0xff101216 };
        inline const juce::Colour accent       { 0xff3fb6a8 };
        inline const juce::Colour accentStrong { 0xff2fd3c0 };
        inline const juce::Colour text         { 0xffe6e8ec };
        inline const juce::Colour textDim      { 0xff8a90a0 };
        inline const juce::Colour good         { 0xff4cd07d };
        inline const juce::Colour warning      { 0xffe0a03a };
        inline const juce::Colour bad          { 0xffe05a5a };
        inline const juce::Colour outline      { 0xff333844 };
    }

    juce::Font makeFont (float height, bool bold = false);

    /**
        Convierte un literal UTF-8 (tildes, eñes, símbolos) en juce::String.
        juce::String ("...") asume ASCII, así que todo texto con acentos debe pasar por aquí.
    */
    inline juce::String utf8 (const char* text)
    {
        return juce::String::fromUTF8 (text);
    }

    class AmtLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        AmtLookAndFeel();

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                                   bool isMouseOverButton, bool isButtonDown) override;

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        juce::Font getPopupMenuFont() override;
    };
}
