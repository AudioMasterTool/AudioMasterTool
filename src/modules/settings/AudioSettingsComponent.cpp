#include "modules/settings/AudioSettingsComponent.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    AudioSettingsComponent::AudioSettingsComponent (AudioEngine& engine)
        : selector (engine.getDeviceManager(),
                    0, 16,  // entradas mín/máx (interfaces con varias entradas para instrumentos)
                    0, 8,   // salidas mín/máx (las 3-4, para los auriculares de la mesa de DJ)
                    false,  // MIDI de entrada (se gestiona en «Dispositivos»)
                    false,  // MIDI de salida
                    true,   // canales como pares estéreo
                    false)  // mostrar opciones avanzadas sin botón
    {
        help.setText (ui::utf8 ("• Usa \"Windows Audio\" (WASAPI). El modo \"Exclusive\" da menos latencia, pero bloquea la tarjeta para otros programas.\n• Un búfer de 128–256 muestras es un buen equilibrio. Si oyes cortes o chasquidos, súbelo.\n• Para el afinador activa la entrada donde esté conectado el micrófono o la guitarra.\n• Si el afinador no recibe señal: Configuración de Windows > Privacidad y seguridad > Micrófono > permitir que las aplicaciones de escritorio accedan al micrófono."),
                      juce::dontSendNotification);
        help.setFont (ui::makeFont (14.5f));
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
        ui::drawPlate (g, plateBounds.toFloat(), true, 12.0f);
        ui::drawRecess (g, helpBounds.toFloat(), 10.0f);
    }

    void AudioSettingsComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 18);

        helpBounds = area.removeFromBottom (112);
        help.setBounds (helpBounds.reduced (18, 10));
        area.removeFromBottom (14);

        plateBounds = area;
        area = area.reduced (24, 22);
        viewport.setBounds (area);

        const int width = juce::jmin (760, area.getWidth() - viewport.getScrollBarThickness());
        selector.setSize (width, juce::jmax (selector.getHeight(), 420));
    }
}
