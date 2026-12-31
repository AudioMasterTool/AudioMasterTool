#pragma once

#include "keys/Shortcuts.h"

namespace amt::modules
{
    /** Lo que se puede hacer en el Estudio con el teclado (y desde sus menús). */
    enum class StudioCommand
    {
        none, play, record, toStart, tapTempo, capture, loop, click,
        undo, redo, cut, copy, paste, duplicate, remove, split, selectAll, selectTrack,
        marker, nextMarker, previousMarker, write, taller, shorter, zoomIn, zoomOut,
        save, saveAs, exportMix, addTrack, meters, mono, dim,
        newProject, openProject, importFile, masterMix, masterTrack,
        showMixer, showEditor, showEffects, showBrowser, browseInstruments, browseEffects, browseLoops, browseFiles,
        toolArrow, toolRange, toolSplit, toolErase, toolPaint, snap,
        mute, solo, arm, monitor, automation, loopSelection, zoomFull, zoomSelection,
        group, ungroup, ripple, lanes, cursorLeft, cursorRight, trackUp, trackDown
    };

    /**
        Las órdenes del Estudio, por su nombre en keys::areas(): aquí solo se pasa de una cosa a la otra.
        Una orden nueva se añade al enum, a la tabla de Shortcuts.cpp y a src/keys/ShortcutTables.cpp.
    */
    class StudioShortcuts
    {
    public:
        static const char* id (StudioCommand command);
        static const keys::Command& info (StudioCommand command);

        StudioCommand find (const juce::KeyPress& key) const;
        /** La primera tecla de una orden, para enseñarla, o vacío si no tiene. */
        juce::String text (StudioCommand command) const                                    { return keys::shortcuts().text ("studio", id (command)); }
        /** Ver keys::Shortcuts::withKey. */
        juce::String withKey (const juce::String& translated, StudioCommand command) const { return keys::shortcuts().withKey (translated, "studio", id (command)); }
    };
}
