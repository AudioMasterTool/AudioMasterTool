#include "modules/settings/AudioSettingsComponent.h"
#include "ui/AmtLookAndFeel.h"

namespace amt::modules
{
    AudioSettingsComponent::AudioSettingsComponent (AudioEngine& engine)
        : selector (engine.getDeviceManager(),
                    0, 2,   // entradas mín/máx
                    0, 2,   // salidas mín/máx
                    false,  // MIDI de entrada (se añadirá con la caja de ritmos)
                    false,  // MIDI de salida
                    true,   // canales como pares estéreo
                    false)  // mostrar opciones avanzadas sin botón
    {
        title.setText ("Ajustes de audio", juce::dontSendNotification);
        title.setFont (ui::makeFont (22.0f, true));
        addAndMakeVisible (title);

        help.setText (ui::utf8 ("• Usa \"Windows Audio\" (WASAPI). El modo \"Exclusive\" da menos latencia, pero bloquea la tarjeta para otros programas.\n• Un búfer de 128–256 muestras es un buen equilibrio. Si oyes cortes o chasquidos, súbelo.\n• Para el afinador activa la entrada donde esté conectado el micrófono o la guitarra.\n• Si el afinador no recibe señal: Configuración de Windows > Privacidad y seguridad > Micrófono > permitir que las aplicaciones de escritorio accedan al micrófono."),
                      juce::dontSendNotification);
        help.setFont (ui::makeFont (14.0f));
        help.setColour (juce::Label::textColourId, ui::Colours::textDim);
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);

        selector.setItemHeight (28);
        viewport.setViewedComponent (&selector, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
    }

    void AudioSettingsComponent::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
    }

    void AudioSettingsComponent::resized()
    {
        auto area = getLocalBounds().reduced (24);
        title.setBounds (area.removeFromTop (34));
        help.setBounds (area.removeFromBottom (96));
        area.removeFromBottom (8);
        viewport.setBounds (area);

        const int width = juce::jmin (760, area.getWidth() - viewport.getScrollBarThickness());
        selector.setSize (width, juce::jmax (selector.getHeight(), 420));
    }
}
