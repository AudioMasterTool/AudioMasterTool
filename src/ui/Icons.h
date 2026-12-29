#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::ui
{
    /** Iconos vectoriales de línea, dibujados en una caja de 24 × 24. */
    enum class Icon
    {
        none,
        home,
        metronome,
        tuner,
        converter,
        sliders,
        chevronLeft,
        chevronRight,
        plus,
        folder,
        remove,
        trash,
        play,
        stop,
        tap,
        gear,
        plug,
        piano,
        star,
        starFilled,
        search,
        refresh,
        window,
        speaker,
        sound,
        record,
        studio,
        pedal,
        download,
        library,
        save,
        open,
        upload,
        headphones,
        drum,
        score,
        practice,
        stems,
        globe,
        mic,
        help,
        undo,
        redo,
        loop,
        master,
        analysis,
        mastering,
        editor,
        compose,
        tag,
        dj,
        pause,
        learn,
        cursor,
        range,
        cut,
        eraser,
        pencil,
        magnet,
        mixer,
        sidePanel,
        ripple
    };

    /** Trazo del icono en coordenadas 0..24. */
    juce::Path iconPath (Icon icon);

    /** true si el icono se rellena en lugar de trazarse. */
    bool isFilledIcon (Icon icon);

    /** Dibuja el icono escalado para ocupar el área (manteniendo proporciones). */
    void drawIcon (juce::Graphics&, Icon icon, juce::Rectangle<float> area, juce::Colour colour, float strokeWidth = 1.8f);
}
