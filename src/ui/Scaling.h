#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

/**
    Tamaño de la interfaz y de la letra. Se cambian al momento, sin reiniciar.

    - Interfaz: todo crece a la vez (letra, botones, ondas) y sigue siendo nítido. Es la escala global de JUCE,
      que se suma a la de Windows.
    - Letra: solo el texto; los paneles se quedan como están. makeFont(), titleFont() y displayFont() ya la cuentan.
*/
namespace amt::ui::scaling
{
    /** Porcentajes que se ofrecen, de menor a mayor. */
    const std::vector<int>& interfaceSizes();
    const std::vector<int>& textSizes();

    /** Pone lo guardado en los ajustes. Hay que llamarlo antes de crear la primera ventana. */
    void load (const juce::PropertiesFile& settings);

    /** Lo elegido. */
    int interfaceSize() noexcept;
    int textSize() noexcept;
    /** Por cuánto se multiplica la altura de la letra. */
    float textFactor() noexcept;

    /** El mayor tamaño de interfaz con el que la ventana cabe en la pantalla. */
    int largestInterfaceSize();
    /** El mayor de 'sizes' que cabe en ese espacio (el de la pantalla al 100 %); al menos, el menor. Sin efectos: con pruebas. */
    int largestThatFits (const std::vector<int>& sizes, juce::Rectangle<int> screenAt100, int neededWidth, int neededHeight);
    /** El siguiente de 'sizes' hacia arriba o hacia abajo desde 'current', aunque 'current' no esté en la lista. */
    int step (const std::vector<int>& sizes, int current, bool up);

    /** Cambian el tamaño, lo guardan y rehacen las ventanas abiertas. */
    void setInterfaceSize (int percent, juce::PropertiesFile& settings);
    void setTextSize (int percent, juce::PropertiesFile& settings);

    /** Avisa a quien enseña estos ajustes de que han cambiado (también con el teclado). */
    juce::ChangeBroadcaster& changes();

    /** Lo menos que mide la ventana principal, a tamaño 100 %. */
    constexpr int minWindowWidth = 980, minWindowHeight = 660;
}
