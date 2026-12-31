#include "modules/studio/Shortcuts.h"

namespace amt::modules
{
    namespace
    {
        using C = StudioCommand;
        struct Named { StudioCommand command; const char* id; };
        constexpr Named names[] {
            { C::play, "play" }, { C::record, "record" }, { C::toStart, "start" }, { C::loop, "loop" },
            { C::loopSelection, "loop.selection" }, { C::click, "click" }, { C::tapTempo, "tap" }, { C::capture, "capture" },
            { C::marker, "marker" }, { C::nextMarker, "marker.next" }, { C::previousMarker, "marker.prev" }, { C::toolArrow, "tool.arrow" },
            { C::toolRange, "tool.range" }, { C::toolSplit, "tool.split" }, { C::toolErase, "tool.erase" }, { C::toolPaint, "tool.paint" },
            { C::snap, "snap" }, { C::undo, "undo" }, { C::redo, "redo" }, { C::cut, "cut" },
            { C::copy, "copy" }, { C::paste, "paste" }, { C::duplicate, "duplicate" }, { C::remove, "delete" },
            { C::split, "split" }, { C::selectAll, "select.all" }, { C::selectTrack, "select.track" }, { C::addTrack, "track.add" },
            { C::mute, "mute" }, { C::solo, "solo" }, { C::arm, "arm" }, { C::monitor, "monitor" },
            { C::automation, "automation" }, { C::taller, "taller" }, { C::shorter, "shorter" }, { C::write, "write" },
            { C::meters, "meters" }, { C::masterMix, "master.mix" }, { C::masterTrack, "master.track" }, { C::mono, "mono" },
            { C::dim, "dim" }, { C::showEditor, "view.editor" }, { C::showMixer, "view.mixer" }, { C::showEffects, "view.effects" },
            { C::showBrowser, "view.browser" }, { C::browseInstruments, "browse.instruments" }, { C::browseEffects, "browse.effects" }, { C::browseLoops, "browse.loops" },
            { C::browseFiles, "browse.files" }, { C::zoomIn, "zoom.in" }, { C::zoomOut, "zoom.out" }, { C::zoomFull, "zoom.full" },
            { C::zoomSelection, "zoom.selection" }, { C::newProject, "new" }, { C::openProject, "open" }, { C::save, "save" },
            { C::saveAs, "save.as" }, { C::importFile, "import" }, { C::exportMix, "export" },
            { C::group, "group" }, { C::ungroup, "ungroup" }, { C::ripple, "ripple" }, { C::lanes, "lanes" },
            { C::cursorLeft, "cursor.left" }, { C::cursorRight, "cursor.right" }, { C::trackUp, "track.up" }, { C::trackDown, "track.down" },
        };
    }

    const char* StudioShortcuts::id (StudioCommand command)
    {
        for (const auto& n : names)
            if (n.command == command)
                return n.id;
        jassertfalse;
        return "";
    }

    const keys::Command& StudioShortcuts::info (StudioCommand command)
    {
        const auto* found = keys::findCommand ("studio", id (command));
        jassert (found != nullptr);
        static const keys::Command none {};
        return found != nullptr ? *found : none;
    }

    StudioCommand StudioShortcuts::find (const juce::KeyPress& key) const
    {
        const auto wanted = keys::find ("studio", key);
        for (const auto& n : names)
            if (wanted == n.id)
                return n.command;
        return C::none;
    }
}
