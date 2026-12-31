// Lo que relaciona unas pistas y unas tomas con otras: carpetas, VCA, grupos, varias tomas a la vez, edición ripple,
// carriles de tomas alternativas y pedales de una sola toma.
#include "studio/StudioEngine.h"

#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>

namespace amt::studio
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr double maxClipTailSeconds = 20.0;     // lo más que siguen sonando los pedales de una toma cuando acaba
        constexpr float silenceLevel = 3.1623e-5f;      // -90 dBFS
        const AutomationId volumeOf { AutomationTarget::volume, 0, {} };
    }

    void StudioEngine::changed()
    {
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::asOneUndo (const std::function<void()>& edits)
    {
        const int before = undoPushes;
        edits();
        const auto extra = std::min (static_cast<size_t> (std::max (0, undoPushes - before - 1)), undoStack.size());
        undoStack.erase (undoStack.end() - static_cast<std::ptrdiff_t> (extra), undoStack.end());
    }

    // =====================================================================================
    // Carpetas
    // =====================================================================================
    bool StudioEngine::isParent (int trackIndex) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return false;
        const int id = tracks[static_cast<size_t> (trackIndex)].id;
        return std::any_of (tracks.begin(), tracks.end(), [id] (const Track& t) { return t.folder == id; });
    }

    int StudioEngine::folderDepth (int trackIndex) const
    {
        int depth = 0;
        for (int i = trackIndex; juce::isPositiveAndBelow (i, getNumTracks()) && depth <= getNumTracks(); ++depth)
        {
            const int folder = tracks[static_cast<size_t> (i)].folder;
            if (folder == 0)
                break;
            i = trackIndexForId (folder);
        }
        return depth;
    }

    bool StudioEngine::isInClosedFolder (int trackIndex) const
    {
        int steps = 0;
        for (int i = trackIndex; juce::isPositiveAndBelow (i, getNumTracks()) && steps <= getNumTracks(); ++steps)
        {
            const int folder = tracks[static_cast<size_t> (i)].folder;
            i = folder != 0 ? trackIndexForId (folder) : -1;
            if (i >= 0 && tracks[static_cast<size_t> (i)].controls->viewCollapsed.load())
                return true;
        }
        return false;
    }

    int StudioEngine::endOfFolder (int trackIndex) const
    {
        const int depth = folderDepth (trackIndex);
        int end = trackIndex + 1;
        while (end < getNumTracks() && folderDepth (end) > depth)
            ++end;
        return end;
    }

    void StudioEngine::tidyFolders()
    {
        // Lo que no lleva a una carpeta (o a un bus), o da la vuelta, sale fuera; igual con los VCA
        for (auto& t : tracks)
        {
            const int parent = t.folder != 0 ? trackIndexForId (t.folder) : -1;
            if (parent < 0 || ! (tracks[static_cast<size_t> (parent)].isFolder() || tracks[static_cast<size_t> (parent)].isBus()))
                t.folder = 0;
            const int vca = t.vca != 0 ? trackIndexForId (t.vca) : -1;
            if (vca < 0 || ! tracks[static_cast<size_t> (vca)].isVca())
                t.vca = 0;
        }
        for (auto& t : tracks)
        {
            const auto loops = [this, &t] (int Track::* link)
            {
                size_t steps = 0;
                for (int id = t.*link; id != 0; ++steps)
                {
                    if (id == t.id || steps > tracks.size())
                        return true;
                    id = tracks[static_cast<size_t> (trackIndexForId (id))].*link;
                }
                return false;
            };
            if (loops (&Track::folder))
                t.folder = 0;
            if (loops (&Track::vca))
                t.vca = 0;
        }

        std::vector<int> order;
        const std::function<void (int)> place = [&] (int parentId)
        {
            for (const auto& t : tracks)
                if (t.folder == parentId)
                {
                    order.push_back (t.id);
                    if (t.isFolder() || t.isBus())
                        place (t.id);
                }
        };
        place (0);
        std::vector<Track> sorted;
        sorted.reserve (tracks.size());
        for (const int id : order)
            sorted.push_back (std::move (tracks[static_cast<size_t> (trackIndexForId (id))]));
        tracks = std::move (sorted);
    }

    bool StudioEngine::canSetTrackFolder (int trackIndex, int folderId) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return false;
        if (folderId == 0)
            return true;
        const int folder = trackIndexForId (folderId);
        if (folder < 0 || ! (tracks[static_cast<size_t> (folder)].isFolder() || tracks[static_cast<size_t> (folder)].isBus()))
            return false;
        return folder < trackIndex || folder >= endOfFolder (trackIndex);       // ni en sí misma ni en algo que lleva dentro
    }

    bool StudioEngine::setTrackFolder (int trackIndex, int folderId)
    {
        if (structureLocked() || ! canSetTrackFolder (trackIndex, folderId))
            return false;
        const int before = tracks[static_cast<size_t> (trackIndex)].folder;
        if (before == folderId)
            return false;
        pushUndo (folderId != 0 ? u ("Meter en una carpeta") : u ("Sacar de la carpeta"));
        int movedId = 0;
        {
            const juce::ScopedLock sl (prepareLock);
            // La última de su carpeta nueva; al salir, justo detrás de la carpeta más exterior en la que estaba
            int anchor = folderId != 0 ? trackIndexForId (folderId) : trackIndex;
            if (folderId == 0)
                while (tracks[static_cast<size_t> (anchor)].folder != 0)
                    anchor = trackIndexForId (tracks[static_cast<size_t> (anchor)].folder);
            const int anchorId = tracks[static_cast<size_t> (anchor)].id;
            const int end = endOfFolder (trackIndex);
            movedId = tracks[static_cast<size_t> (trackIndex)].id;
            std::vector<Track> block (std::make_move_iterator (tracks.begin() + trackIndex), std::make_move_iterator (tracks.begin() + end));
            tracks.erase (tracks.begin() + trackIndex, tracks.begin() + end);
            block.front().folder = folderId;
            const int at = endOfFolder (trackIndexForId (anchorId));
            tracks.insert (tracks.begin() + at, std::make_move_iterator (block.begin()), std::make_move_iterator (block.end()));
            tidyFolders();
        }
        // Dentro de un bus sale por él; al dejarlo, al máster
        const int index = trackIndexForId (movedId);
        const auto isBusId = [this] (int id) { const int i = trackIndexForId (id); return i >= 0 && tracks[static_cast<size_t> (i)].isBus(); };
        auto& t = tracks[static_cast<size_t> (index)];
        if (! t.isControl())
        {
            if (isBusId (folderId) && ! routeWouldLoop (index, folderId))
                t.outputBus = folderId;
            else if (before != 0 && t.outputBus == before)
                t.outputBus = 0;
        }
        changed();
        return true;
    }

    bool StudioEngine::placeTrack (int trackIndex, int besideIndex, bool after)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || ! juce::isPositiveAndBelow (besideIndex, getNumTracks()) || structureLocked())
            return false;
        const int end = endOfFolder (trackIndex);
        if (besideIndex >= trackIndex && besideIndex < end)
            return false;                       // la misma, o algo que lleva dentro
        const int id = tracks[static_cast<size_t> (trackIndex)].id, besideId = tracks[static_cast<size_t> (besideIndex)].id;
        const int folder = tracks[static_cast<size_t> (besideIndex)].folder;
        const bool sameFolder = tracks[static_cast<size_t> (trackIndex)].folder == folder;
        if (sameFolder && (after ? endOfFolder (besideIndex) == trackIndex : end == besideIndex))
            return false;                       // ya está ahí
        asOneUndo ([&]
        {
            if (! sameFolder)
                setTrackFolder (trackIndex, folder);         // si es un bus, también cambia por dónde sale
            pushUndo (u ("Mover pista"));
            const int from = trackIndexForId (id), to = endOfFolder (from);
            {
                const juce::ScopedLock sl (prepareLock);
                std::vector<Track> block (std::make_move_iterator (tracks.begin() + from), std::make_move_iterator (tracks.begin() + to));
                tracks.erase (tracks.begin() + from, tracks.begin() + to);
                const int beside = trackIndexForId (besideId);
                const int at = after ? endOfFolder (beside) : beside;
                tracks.insert (tracks.begin() + at, std::make_move_iterator (block.begin()), std::make_move_iterator (block.end()));
                tidyFolders();
            }
        });
        undoStack.back().description = u ("Mover pista");
        changed();
        return true;
    }

    bool StudioEngine::dropPedal (int fromTrack, int pedalUid, int toTrack, int at)
    {
        auto* source = chainOf (fromTrack);
        auto* target = chainOf (toTrack);
        if (source == nullptr || target == nullptr || exporting.load())
            return false;
        if (toTrack != masterIndex && (tracks[static_cast<size_t> (toTrack)].isFrozen() || tracks[static_cast<size_t> (toTrack)].isControl()))
            return false;
        int index = 0;
        while (index < source->size() && source->getSlot (index)->getUid() != pedalUid)
            ++index;
        if (index == source->size())
            return false;
        const int place = at < 0 ? target->size() : std::min (at, target->size());
        if (source == target)
        {
            const int to = place > index ? place - 1 : place;
            if (to == index)
                return false;
            beginMixerChange ({}, u ("Mover pedal"));
            target->move (index, to);
            chainStructureChanged (toTrack);
            return true;
        }

        const auto whole = source->saveState();
        const auto* saved = whole->getChildElement (index);
        if (saved == nullptr)
            return false;
        juce::XmlElement one (whole->getTagName());
        auto copy = std::make_unique<juce::XmlElement> (*saved);
        copy->removeAttribute ("uid");
        if (const int key = source->getSlot (index)->getKeyTrack(); key > 0
            && (toTrack == masterIndex || tracks[static_cast<size_t> (toTrack)].id == key || sidechainWouldLoop (toTrack, key)))
            copy->removeAttribute ("keyTrack");
        one.addChildElement (copy.release());

        const int before = target->size();
        beginMixerChange ({}, u ("Copiar pedal"));
        auto plugins = target->restoreBuiltins (one);
        if (target->size() == before)
            return false;
        if (place < before)
            target->move (before, place);
        if (! plugins.empty())
            restorePlugins (toTrack == masterIndex ? masterId : tracks[static_cast<size_t> (toTrack)].id, std::move (plugins));
        chainStructureChanged (toTrack);
        return true;
    }

    int StudioEngine::addFolder (const juce::String& name, const std::vector<int>& trackIndexes)
    {
        if (! hasProject() || structureLocked() || getNumTracks() >= maxTracks)
            return -1;
        std::set<int> chosen;
        for (const int i : trackIndexes)
            if (juce::isPositiveAndBelow (i, getNumTracks()))
                chosen.insert (i);

        pushUndo (u ("Crear carpeta"));
        Track folder;
        folder.id = ++lastTrackId;
        folder.name = name.isNotEmpty() ? name : u ("Carpeta");
        folder.colour = chosen.empty() ? colourForIndex (getNumTracks()) : tracks[static_cast<size_t> (*chosen.begin())].colour;
        folder.source = TrackSource::folder;
        folder.controls->volume.store (1.0f);
        const int id = folder.id;
        {
            const juce::ScopedLock sl (prepareLock);
            const int at = chosen.empty() ? getNumTracks() : *chosen.begin();
            folder.folder = chosen.empty() ? 0 : tracks[static_cast<size_t> (at)].folder;
            // De una carpeta elegida se mueve ella, con lo suyo dentro
            std::vector<int> ids;
            for (const int i : chosen)
            {
                bool inside = false;
                for (int up = trackIndexForId (tracks[static_cast<size_t> (i)].folder); up >= 0 && tracks[static_cast<size_t> (i)].folder != 0;
                     up = tracks[static_cast<size_t> (up)].folder != 0 ? trackIndexForId (tracks[static_cast<size_t> (up)].folder) : -1)
                    inside = inside || chosen.count (up) != 0;
                if (! inside)
                    ids.push_back (tracks[static_cast<size_t> (i)].id);
            }
            tracks.insert (tracks.begin() + at, std::move (folder));
            for (auto& t : tracks)
                if (std::find (ids.begin(), ids.end(), t.id) != ids.end())
                    t.folder = id;
            tidyFolders();
        }
        changed();
        return trackIndexForId (id);
    }

    void StudioEngine::dropTrackReferences (const Track& removed)
    {
        const juce::ScopedLock sl (prepareLock);
        for (auto& t : tracks)
        {
            if (t.folder == removed.id)
                t.folder = removed.folder;
            if (t.vca == removed.id)
                t.vca = removed.vca;
        }
        auditioned.erase (removed.id);
        std::erase_if (trackGroups, [this] (const TrackGroup& g) { return std::none_of (tracks.begin(), tracks.end(), [&g] (const Track& t) { return t.group == g.id; }); });
        tidyFolders();
    }

    // =====================================================================================
    // VCA
    // =====================================================================================
    std::vector<int> StudioEngine::controllersOf (int trackIndex) const
    {
        std::vector<int> found;
        const std::function<void (int)> follow = [&] (int index)
        {
            const auto& t = tracks[static_cast<size_t> (index)];
            // Un bus que hace de carpeta no manda así: ya suma el sonido de lo que lleva dentro
            int folder = t.folder != 0 ? trackIndexForId (t.folder) : -1;
            for (size_t steps = 0; folder >= 0 && ! tracks[static_cast<size_t> (folder)].isFolder() && steps < tracks.size(); ++steps)
                folder = tracks[static_cast<size_t> (folder)].folder != 0 ? trackIndexForId (tracks[static_cast<size_t> (folder)].folder) : -1;
            for (const int control : { folder, t.vca != 0 ? trackIndexForId (t.vca) : -1 })
                if (control >= 0 && control != trackIndex && tracks[static_cast<size_t> (control)].isControl() && std::find (found.begin(), found.end(), control) == found.end())
                {
                    found.push_back (control);
                    follow (control);
                }
        };
        if (juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            follow (trackIndex);
        return found;
    }

    float StudioEngine::getControlGain (int trackIndex) const
    {
        float gain = 1.0f;
        for (const int i : controllersOf (trackIndex))
        {
            const auto& c = *tracks[static_cast<size_t> (i)].controls;
            gain *= c.mute.load() ? 0.0f : c.volume.load();
        }
        return gain;
    }

    bool StudioEngine::canSetTrackVca (int trackIndex, int vcaId) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return false;
        if (vcaId == 0)
            return true;
        const int vca = trackIndexForId (vcaId);
        if (vca < 0 || vca == trackIndex || ! tracks[static_cast<size_t> (vca)].isVca())
            return false;
        const auto above = controllersOf (vca);
        return std::find (above.begin(), above.end(), trackIndex) == above.end();
    }

    bool StudioEngine::setTrackVca (int trackIndex, int vcaId)
    {
        if (structureLocked() || ! canSetTrackVca (trackIndex, vcaId) || tracks[static_cast<size_t> (trackIndex)].vca == vcaId)
            return false;
        pushUndo (u ("Cambiar de VCA"));
        tracks[static_cast<size_t> (trackIndex)].vca = vcaId;
        changed();
        return true;
    }

    int StudioEngine::addVca (const juce::String& name, const std::vector<int>& trackIndexes)
    {
        if (! hasProject() || structureLocked() || getNumTracks() >= maxTracks)
            return -1;
        pushUndo (u ("Crear VCA"));
        Track vca;
        vca.id = ++lastTrackId;
        vca.name = name.isNotEmpty() ? name : juce::String ("VCA");
        vca.colour = colourForIndex (getNumTracks());
        vca.source = TrackSource::vca;
        vca.controls->volume.store (1.0f);
        const int id = vca.id;
        {
            const juce::ScopedLock sl (prepareLock);
            tracks.push_back (std::move (vca));
        }
        for (const int i : trackIndexes)
            if (canSetTrackVca (i, id))
                tracks[static_cast<size_t> (i)].vca = id;
        changed();
        return trackIndexForId (id);
    }

    // =====================================================================================
    // Grupos
    // =====================================================================================
    const TrackGroup* StudioEngine::findGroup (int groupId) const noexcept
    {
        const auto it = std::find_if (trackGroups.begin(), trackGroups.end(), [groupId] (const TrackGroup& g) { return g.id == groupId; });
        return groupId != 0 && it != trackGroups.end() ? &*it : nullptr;
    }

    int StudioEngine::createGroup (const juce::String& name, const std::vector<int>& trackIndexes)
    {
        if (structureLocked() || std::none_of (trackIndexes.begin(), trackIndexes.end(), [this] (int i) { return juce::isPositiveAndBelow (i, getNumTracks()); }))
            return 0;
        pushUndo (u ("Agrupar pistas"));
        TrackGroup g;
        g.id = ++lastGroupId;
        g.name = name.isNotEmpty() ? name : u ("Grupo ") + juce::String (g.id);
        for (const int i : trackIndexes)
            if (juce::isPositiveAndBelow (i, getNumTracks()))
                tracks[static_cast<size_t> (i)].group = g.id;
        const int id = g.id;
        trackGroups.push_back (std::move (g));
        std::erase_if (trackGroups, [this] (const TrackGroup& x) { return std::none_of (tracks.begin(), tracks.end(), [&x] (const Track& t) { return t.group == x.id; }); });
        changed();
        return id;
    }

    void StudioEngine::setTrackGroup (int trackIndex, int groupId)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || tracks[static_cast<size_t> (trackIndex)].group == groupId
            || (groupId != 0 && findGroup (groupId) == nullptr))
            return;
        pushUndo (groupId != 0 ? u ("Agrupar pistas") : u ("Sacar del grupo"));
        tracks[static_cast<size_t> (trackIndex)].group = groupId;
        std::erase_if (trackGroups, [this] (const TrackGroup& x) { return std::none_of (tracks.begin(), tracks.end(), [&x] (const Track& t) { return t.group == x.id; }); });
        changed();
    }

    void StudioEngine::setGroup (const TrackGroup& edited)
    {
        const auto it = std::find_if (trackGroups.begin(), trackGroups.end(), [&edited] (const TrackGroup& g) { return g.id == edited.id; });
        if (it == trackGroups.end() || structureLocked())
            return;
        pushUndo (u ("Cambiar el grupo"));
        *it = edited;
        changed();
    }

    void StudioEngine::removeGroup (int groupId)
    {
        if (findGroup (groupId) == nullptr || structureLocked())
            return;
        pushUndo (u ("Deshacer el grupo"));
        for (auto& t : tracks)
            if (t.group == groupId)
                t.group = 0;
        std::erase_if (trackGroups, [groupId] (const TrackGroup& g) { return g.id == groupId; });
        changed();
    }

    std::vector<int> StudioEngine::mixGroupOf (int trackIndex) const
    {
        std::vector<int> list { trackIndex };
        if (! groupsActive || ! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return list;
        const int id = tracks[static_cast<size_t> (trackIndex)].group;
        if (const auto* g = findGroup (id); g != nullptr && g->linkMix)
            for (int i = 0; i < getNumTracks(); ++i)
                if (i != trackIndex && tracks[static_cast<size_t> (i)].group == id)
                    list.push_back (i);
        return list;
    }

    std::vector<int> StudioEngine::editGroupOf (int trackIndex) const
    {
        std::vector<int> list { trackIndex };
        if (! groupsActive || ! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return list;
        const int id = tracks[static_cast<size_t> (trackIndex)].group;
        if (const auto* g = findGroup (id); g != nullptr && g->linkEdit)
            for (int i = 0; i < getNumTracks(); ++i)
                if (i != trackIndex && tracks[static_cast<size_t> (i)].group == id && tracks[static_cast<size_t> (i)].takesClips())
                    list.push_back (i);
        return list;
    }

    void StudioEngine::moveControl (int trackIndex, const AutomationId& id, float value, const juce::String& undoKey)
    {
        const bool canLink = id.target == AutomationTarget::volume || id.target == AutomationTarget::mute;
        const auto linked = canLink ? mixGroupOf (trackIndex) : std::vector<int> { trackIndex };
        const juce::String trackKey (trackIndex == masterIndex || ! juce::isPositiveAndBelow (trackIndex, getNumTracks()) ? 0 : tracks[static_cast<size_t> (trackIndex)].id);
        if (linked.size() < 2 || ! std::isfinite (value))
        {
            moveOneControl (trackIndex, id, value, undoKey.isNotEmpty() ? undoKey + trackKey : juce::String());
            return;
        }
        // Todas a la vez, en un solo paso de deshacer. El volumen guarda la diferencia en decibelios que había al empezar
        const auto key = "group:" + juce::String (automationKey (id.target)) + ":" + trackKey;
        const auto baseOf = [&] (int index)
        {
            const auto it = linkBase.find (tracks[static_cast<size_t> (index)].id);
            return it != linkBase.end() ? it->second : getControlValue (index, id);
        };
        const float leader = id.target == AutomationTarget::volume ? baseOf (trackIndex) : 0.0f;
        std::vector<float> values;
        for (const int index : linked)
            values.push_back (index == trackIndex || id.target == AutomationTarget::mute ? value
                              : leader > 1.0e-4f ? std::clamp (baseOf (index) * value / leader, 0.0f, 1.5f) : getControlValue (index, id));
        for (size_t i = 0; i < linked.size(); ++i)
            moveOneControl (linked[i], id, values[i], key);
    }

    void StudioEngine::beginControlGesture (int trackIndex, const AutomationId& id)
    {
        linkBase.clear();
        const auto linked = id.target == AutomationTarget::volume ? mixGroupOf (trackIndex) : std::vector<int> { trackIndex };
        if (linked.size() > 1)
            for (const int index : linked)
                linkBase[tracks[static_cast<size_t> (index)].id] = getControlValue (index, id);
        for (const int index : linked)
            beginOneGesture (index, id);
    }

    void StudioEngine::endControlGesture (int trackIndex, const AutomationId& id)
    {
        const auto linked = id.target == AutomationTarget::volume ? mixGroupOf (trackIndex) : std::vector<int> { trackIndex };
        if (linked.size() < 2)
        {
            linkBase.clear();
            endOneGesture (trackIndex, id);
            return;
        }
        // Escribiendo automatización, cada una guarda su curva; deshacer las quita juntas
        const int pushedBefore = undoPushes;
        for (const int index : linked)
            endOneGesture (index, id);
        const int pushed = undoPushes - pushedBefore;
        if (pushed > 1 && static_cast<int> (undoStack.size()) >= pushed)
        {
            undoStack.erase (undoStack.end() - (pushed - 1), undoStack.end());
            for (const int index : linked)
                if (const auto base = linkBase.find (tracks[static_cast<size_t> (index)].id); base != linkBase.end())
                    setInSnapshot (undoStack.back(), index, id, base->second);
        }
        linkBase.clear();
    }

    void StudioEngine::setSolo (int trackIndex, bool solo)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return;
        beginMixerChange ({}, u ("Solo"));
        for (const int index : mixGroupOf (trackIndex))
            tracks[static_cast<size_t> (index)].controls->solo.store (solo);
        dirty = true;
    }

    // =====================================================================================
    // Identidad de las tomas
    // =====================================================================================
    void StudioEngine::adoptClips()
    {
        std::set<int> seen;
        std::map<int, int> ownerOf;                         // pedales de toma -> la primera pista que los usa
        for (auto& t : tracks)
        {
            for (auto& c : t.clips)
                if (c.uid <= 0 || ! seen.insert (c.uid).second)
                    seen.insert (c.uid = ++lastClipUid);
            // Una cadena no puede sonar en dos pistas a la vez: la segunda se queda con una copia
            std::map<int, int> copies;
            t.forEachClipList ([&] (std::vector<TrackClip>& list)
            {
                for (auto& c : list)
                {
                    if (c.fx == 0)
                        continue;
                    const auto known = clipFx.find (c.fx);
                    if (known == clipFx.end())
                    {
                        c.fx = 0;
                        continue;
                    }
                    if (ownerOf.emplace (c.fx, t.id).first->second == t.id)
                        continue;
                    auto& copy = copies[c.fx];
                    if (copy == 0)
                    {
                        copy = cloneClipFx (*known->second);
                        ownerOf[copy] = t.id;
                    }
                    c.fx = copy;
                }
            });
        }
    }

    int StudioEngine::cloneClipFx (const ClipFx& source)
    {
        const int id = ++lastClipFx;
        auto copy = std::make_shared<ClipFx>();
        if (sampleRate.load() > 0.0)
            copy->chain->prepare (sampleRate.load(), std::min (blockSize.load(), maxChunk));
        if (auto plugins = copy->chain->restoreBuiltins (*source.chain->saveState()); ! plugins.empty())
            clonedPlugins.plugins.emplace_back (clipFxOwner - id, std::move (plugins));
        clipFx[id] = std::move (copy);
        return id;
    }

    void StudioEngine::renewCopies (std::vector<TrackClip>& copies, std::map<int, int>& newGroups, std::map<int, int>& newFx)
    {
        for (auto& c : copies)
        {
            c.uid = 0;
            if (c.group != 0)
            {
                auto& group = newGroups[c.group];
                if (group == 0)
                    group = ++lastClipGroup;
                c.group = group;
            }
            if (c.fx != 0)
            {
                auto& fx = newFx[c.fx];
                if (const auto known = clipFx.find (c.fx); fx == 0 && known != clipFx.end())
                    fx = cloneClipFx (*known->second);
                c.fx = fx;
            }
        }
    }

    StudioEngine::ClipRef StudioEngine::findClip (int uid) const noexcept
    {
        if (uid > 0)
            for (size_t t = 0; t < tracks.size(); ++t)
                for (size_t k = 0; k < tracks[t].clips.size(); ++k)
                    if (tracks[t].clips[k].uid == uid)
                        return { static_cast<int> (t), static_cast<int> (k) };
        return {};
    }

    TrackClip StudioEngine::fittedEdit (const TrackClip& current, TrackClip c) const
    {
        const auto sourceLength = getClipSourceLength (current.clipId);
        c.clipId = current.clipId;     // la toma no cambia de audio
        c.uid = current.uid;
        c.start = std::max<std::int64_t> (0, c.start);
        c.offset = std::clamp<std::int64_t> (c.offset, 0, std::max<std::int64_t> (0, sourceLength - minClipLength));
        c.length = std::clamp<std::int64_t> (c.length, std::min (minClipLength, sourceLength - c.offset), sourceLength - c.offset);
        return clampFades (c);
    }

    // =====================================================================================
    // Varias tomas a la vez
    // =====================================================================================
    std::vector<int> StudioEngine::withGroups (const std::vector<int>& uids) const
    {
        std::set<int> clipGroups;
        for (const int uid : uids)
            if (const auto at = findClip (uid); at.track >= 0)
                if (const int g = tracks[static_cast<size_t> (at.track)].clips[static_cast<size_t> (at.clip)].group; g != 0)
                    clipGroups.insert (g);
        auto all = uids;
        for (const auto& t : tracks)
            for (const auto& c : t.clips)
                if (c.group != 0 && clipGroups.count (c.group) != 0 && std::find (all.begin(), all.end(), c.uid) == all.end())
                    all.push_back (c.uid);
        return all;
    }

    bool StudioEngine::canMoveClips (const std::vector<int>& uids, int trackDelta) const
    {
        if (uids.empty() || structureLocked())
            return false;
        for (const int uid : uids)
        {
            const auto at = findClip (uid);
            const int to = at.track + trackDelta;
            if (at.track < 0 || ! juce::isPositiveAndBelow (to, getNumTracks()))
                return false;
            const auto& from = tracks[static_cast<size_t> (at.track)];
            const auto& target = tracks[static_cast<size_t> (to)];
            if (from.isFrozen() || target.isFrozen() || ! target.takesClips() || from.isMidi() != target.isMidi())
                return false;
        }
        return true;
    }

    bool StudioEngine::moveClips (const std::vector<int>& uids, std::int64_t delta, int trackDelta, Ripple ripple)
    {
        if (! canMoveClips (uids, trackDelta))
            return false;
        std::map<int, std::int64_t> firstOf;                // por pista, dónde empieza lo que se mueve
        for (const int uid : uids)
        {
            const auto at = findClip (uid);
            const auto start = tracks[static_cast<size_t> (at.track)].clips[static_cast<size_t> (at.clip)].start;
            const auto it = firstOf.emplace (at.track, start).first;
            it->second = std::min (it->second, start);
        }
        std::int64_t earliest = std::numeric_limits<std::int64_t>::max();
        for (const auto& [track, start] : firstOf)
            earliest = std::min (earliest, start);
        delta = std::max (delta, -earliest);                // juntas hasta el principio: no se deshace la separación
        if (delta == 0 && trackDelta == 0)
            return false;

        pushUndo (uids.size() > 1 ? u ("Mover tomas") : u ("Mover toma"));
        if (ripple != Ripple::off && trackDelta == 0)
        {
            if (ripple == Ripple::all)
                rippleAfter (earliest, delta, {}, ripple, uids);
            else
                for (const auto& [track, start] : firstOf)
                    rippleAfter (start, delta, { track }, ripple, uids);
        }
        // Las movidas quedan encima de las demás, en el orden que tenían entre ellas
        std::vector<std::pair<int, TrackClip>> moving;
        for (int t = 0; t < getNumTracks(); ++t)
        {
            auto& list = tracks[static_cast<size_t> (t)].clips;
            for (auto it = list.begin(); it != list.end();)
            {
                if (std::find (uids.begin(), uids.end(), it->uid) == uids.end())
                {
                    ++it;
                    continue;
                }
                auto clip = *it;
                clip.start += delta;
                moving.emplace_back (t + trackDelta, clip);
                it = list.erase (it);
            }
        }
        for (const auto& [track, clip] : moving)
            tracks[static_cast<size_t> (track)].clips.push_back (clip);
        changed();
        return true;
    }

    bool StudioEngine::deleteClips (const std::vector<int>& uids, Ripple ripple, const juce::String& description)
    {
        if (structureLocked())
            return false;
        std::map<int, std::vector<TimeSpan>> spans;
        for (const int uid : uids)
            if (const auto at = findClip (uid); at.track >= 0)
            {
                const auto& t = tracks[static_cast<size_t> (at.track)];
                if (t.isFrozen())
                    return false;
                const auto& c = t.clips[static_cast<size_t> (at.clip)];
                spans[ripple == Ripple::all ? 0 : at.track].push_back ({ c.start, c.end() });
            }
        if (spans.empty())
            return false;
        pushUndo (description.isNotEmpty() ? description : uids.size() > 1 ? u ("Borrar tomas") : u ("Borrar toma"));
        for (auto& t : tracks)
            std::erase_if (t.clips, [&uids] (const TrackClip& c) { return std::find (uids.begin(), uids.end(), c.uid) != uids.end(); });
        if (ripple != Ripple::off)
            for (auto& [track, list] : spans)
            {
                const auto merged = mergeSpans (std::move (list));
                for (auto s = merged.rbegin(); s != merged.rend(); ++s)         // de atrás adelante: cada uno sigue donde dice
                    rippleAfter (s->to, s->from - s->to, { track }, ripple, {});
            }
        changed();
        return true;
    }

    int StudioEngine::splitClips (const std::vector<int>& uids, std::int64_t at)
    {
        if (structureLocked())
            return 0;
        std::vector<std::pair<int, std::pair<TrackClip, TrackClip>>> cuts;
        for (const int uid : uids)
            if (const auto ref = findClip (uid); ref.track >= 0 && ! tracks[static_cast<size_t> (ref.track)].isFrozen())
            {
                TrackClip left, right;
                if (studio::splitClip (tracks[static_cast<size_t> (ref.track)].clips[static_cast<size_t> (ref.clip)], at, left, right))
                    cuts.push_back ({ uid, { left, right } });
            }
        if (cuts.empty())
            return 0;
        pushUndo (cuts.size() > 1 ? u ("Dividir tomas") : u ("Dividir toma"));
        // Partido un grupo, cada lado es un grupo: si no, el corte no serviría de nada
        std::map<int, int> rightGroups;
        for (auto& [uid, parts] : cuts)
        {
            const auto ref = findClip (uid);
            auto& list = tracks[static_cast<size_t> (ref.track)].clips;
            parts.second.uid = 0;
            if (parts.second.group != 0)
            {
                auto& group = rightGroups[parts.second.group];
                if (group == 0)
                    group = ++lastClipGroup;
                parts.second.group = group;
            }
            list[static_cast<size_t> (ref.clip)] = parts.first;
            list.insert (list.begin() + ref.clip + 1, parts.second);
        }
        // Las del grupo que no se han partido y quedan a la derecha del corte se van con ese lado
        for (auto& t : tracks)
            for (auto& c : t.clips)
                if (const auto g = rightGroups.find (c.group); g != rightGroups.end() && c.start >= at)
                    c.group = g->second;
        changed();
        return static_cast<int> (cuts.size());
    }

    StudioEngine::Clipboard StudioEngine::copyClips (const std::vector<int>& uids) const
    {
        int first = getNumTracks(), last = -1;
        std::int64_t from = std::numeric_limits<std::int64_t>::max(), to = 0;
        for (const int uid : uids)
            if (const auto at = findClip (uid); at.track >= 0)
            {
                const auto& c = tracks[static_cast<size_t> (at.track)].clips[static_cast<size_t> (at.clip)];
                first = std::min (first, at.track);
                last = std::max (last, at.track);
                from = std::min (from, c.start);
                to = std::max (to, c.end());
            }
        Clipboard board;
        if (last < 0)
            return board;
        board.loose = true;
        board.length = to - from;
        for (int t = first; t <= last; ++t)
        {
            auto& pieces = board.tracks.emplace_back();
            for (const auto& c : tracks[static_cast<size_t> (t)].clips)
                if (std::find (uids.begin(), uids.end(), c.uid) != uids.end())
                {
                    pieces.push_back (c);
                    pieces.back().start -= from;
                    pieces.back().uid = 0;
                }
        }
        return board;
    }

    bool StudioEngine::changeClipsGain (const std::vector<int>& uids, float deltaDb)
    {
        if (structureLocked() || uids.empty() || ! std::isfinite (deltaDb))
            return false;
        beginMixerChange ("clips.gain", u ("Volumen de las tomas"));
        for (const int uid : uids)
            if (const auto at = findClip (uid); at.track >= 0 && ! tracks[static_cast<size_t> (at.track)].isFrozen())
            {
                auto& c = tracks[static_cast<size_t> (at.track)].clips[static_cast<size_t> (at.clip)];
                c.gainDb = std::clamp (c.gainDb + deltaDb, minClipGainDb, maxClipGainDb);
            }
        changed();
        return true;
    }

    bool StudioEngine::groupClips (const std::vector<int>& uids)
    {
        if (structureLocked() || uids.size() < 2)
            return false;
        pushUndo (u ("Agrupar tomas"));
        const int group = ++lastClipGroup;
        for (auto& t : tracks)
            for (auto& c : t.clips)
                if (std::find (uids.begin(), uids.end(), c.uid) != uids.end())
                    c.group = group;
        changed();
        return true;
    }

    bool StudioEngine::ungroupClips (const std::vector<int>& uids)
    {
        const auto all = withGroups (uids);
        const auto grouped = [this] (int uid) { const auto at = findClip (uid); return at.track >= 0 && tracks[static_cast<size_t> (at.track)].clips[static_cast<size_t> (at.clip)].group != 0; };
        if (structureLocked() || std::none_of (all.begin(), all.end(), grouped))
            return false;
        pushUndo (u ("Desagrupar tomas"));
        for (auto& t : tracks)
            for (auto& c : t.clips)
                if (std::find (all.begin(), all.end(), c.uid) != all.end())
                    c.group = 0;
        changed();
        return true;
    }

    // =====================================================================================
    // Ripple
    // =====================================================================================
    void StudioEngine::shiftAutomation (Track& track, std::int64_t pivot, std::int64_t delta)
    {
        for (auto& lane : track.automation)
            if (delta > 0)
                insertAutomationTime (lane.points, lane.shape, pivot, delta);
            else if (delta < 0)
                removeAutomationTime (lane.points, lane.shape, std::max<std::int64_t> (0, pivot + delta), pivot);
    }

    void StudioEngine::shiftLanes (Track& track, std::int64_t pivot, std::int64_t delta)
    {
        // Un carril es una pasada seguida: se le abre o se le quita ese tiempo, para que siga alineado con lo que suena
        for (auto& lane : track.lanes)
            if (delta > 0)
                studio::insertTime (lane.clips, pivot, delta, 0);
            else if (delta < 0)
                studio::removeTime (lane.clips, std::max<std::int64_t> (0, pivot + delta), pivot, 0);
    }

    void StudioEngine::rippleAfter (std::int64_t pivot, std::int64_t delta, const std::set<int>& trackIndexes, Ripple ripple, const std::vector<int>& except)
    {
        if (delta == 0 || ripple == Ripple::off)
            return;
        for (int i = 0; i < getNumTracks(); ++i)
        {
            if (ripple == Ripple::track && trackIndexes.count (i) == 0)
                continue;
            auto& t = tracks[static_cast<size_t> (i)];
            shiftClipsAfter (t.clips, pivot, delta, except);
            shiftLanes (t, pivot, delta);
            if (delta > 0)
                studio::insertTime (t.frozenClips, pivot, delta, edgeFadeSamples());
            else
                studio::removeTime (t.frozenClips, std::max<std::int64_t> (0, pivot + delta), pivot, edgeFadeSamples());
            shiftAutomation (t, pivot, delta);
        }
        if (ripple != Ripple::all)
            return;
        for (auto& lane : masterAutomation)
            if (delta > 0)
                insertAutomationTime (lane.points, lane.shape, pivot, delta);
            else
                removeAutomationTime (lane.points, lane.shape, std::max<std::int64_t> (0, pivot + delta), pivot);
        for (auto& m : markers)
            if (m.position >= pivot)
                m.position = std::max<std::int64_t> (0, m.position + delta);
        sortMarkers();
    }

    bool StudioEngine::rippleErase (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to, Ripple ripple, const juce::String& description)
    {
        if (ripple == Ripple::off)
            return eraseRange (firstTrack, lastTrack, from, to, description);
        if (ripple == Ripple::all)
            return removeTime (from, to);
        if (to <= from || structureLocked() || getNumTracks() == 0)
            return false;
        firstTrack = juce::jlimit (0, getNumTracks() - 1, firstTrack);
        lastTrack = juce::jlimit (firstTrack, getNumTracks() - 1, lastTrack);
        for (int t = firstTrack; t <= lastTrack; ++t)
            if (tracks[static_cast<size_t> (t)].isFrozen())
                return false;
        pushUndo (description);
        for (int i = firstTrack; i <= lastTrack; ++i)
        {
            auto& t = tracks[static_cast<size_t> (i)];
            t.forEachClipList ([&] (std::vector<TrackClip>& list) { studio::removeTime (list, from, to, edgeFadeSamples()); });
            shiftAutomation (t, to, from - to);
        }
        changed();
        return true;
    }

    void StudioEngine::rippleTrim (int trackIndex, int clipIndex, const TrackClip& edited, Ripple ripple, const juce::String& description)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr)
            return;
        const auto current = t->clips[static_cast<size_t> (clipIndex)];
        const bool grows = growsMidi (current, edited);
        auto next = fittedEdit (current, edited);
        if (ripple == Ripple::off || (next.length == current.length && ! grows))
        {
            setClipEdit (trackIndex, clipIndex, edited, description);
            return;
        }
        pushUndo (description);
        if (grows)
            next = grownMidi (current, edited, t->name);
        next.start = current.start;
        t->clips[static_cast<size_t> (clipIndex)] = next;
        rippleAfter (current.end(), next.length - current.length, { trackIndex }, ripple, { current.uid });
        changed();
    }

    // =====================================================================================
    // Carriles de tomas
    // =====================================================================================
    namespace
    {
        TakeLane* laneWithId (Track& t, int id)
        {
            for (auto& l : t.lanes)
                if (l.id == id)
                    return &l;
            return nullptr;
        }

        int nextLaneId (const Track& t)
        {
            int id = 0;
            for (const auto& l : t.lanes)
                id = std::max (id, l.id);
            return id + 1;
        }
    }

    bool StudioEngine::createTakeLanes (int trackIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || clipsLocked (trackIndex).isNotEmpty())
            return false;
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        if (t.clips.empty() || ! t.lanes.empty())
            return false;
        pushUndo (u ("Repartir en carriles"));
        for (auto& clipsOfLane : splitIntoLanes (t.clips))
        {
            for (auto& c : clipsOfLane)
                c.uid = c.group = 0;
            const int id = nextLaneId (t);
            t.lanes.push_back ({ id, u ("Toma ") + juce::String (id), std::move (clipsOfLane), {} });
        }
        t.controls->viewLanes.store (true);
        changed();
        return true;
    }

    bool StudioEngine::useTakeLane (int trackIndex, int laneId, std::int64_t from, std::int64_t to)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || clipsLocked (trackIndex).isNotEmpty())
            return false;
        const auto& own = tracks[static_cast<size_t> (trackIndex)].lanes;
        const auto lane = std::find_if (own.begin(), own.end(), [laneId] (const TakeLane& l) { return l.id == laneId; });
        if (lane == own.end())
            return false;
        const auto place = static_cast<size_t> (lane - own.begin());

        std::vector<std::pair<int, std::vector<TrackClip>>> results;
        for (const int index : editGroupOf (trackIndex))
        {
            const auto& t = tracks[static_cast<size_t> (index)];
            if (t.isFrozen() || t.lanes.size() <= place)
                continue;
            std::vector<std::vector<PlacedClip>> lanes;
            for (const auto& l : t.lanes)
                lanes.push_back (l.clips);
            auto edited = t.clips;
            const auto crossfade = t.isMidi() ? std::int64_t { 0 } : static_cast<std::int64_t> (std::llround (projectSampleRate() * overlapCrossfadeSeconds));
            if (useLane (edited, lanes, place, from, to, crossfade))
                results.emplace_back (index, std::move (edited));
        }
        if (results.empty())
            return false;
        pushUndo (u ("Elegir toma"));
        for (auto& [index, edited] : results)
        {
            auto& t = tracks[static_cast<size_t> (index)];
            t.clips = std::move (edited);
            auditioned.erase (t.id);                // se vuelve a oír lo elegido, que es lo que acaba de cambiar
        }
        changed();
        return true;
    }

    void StudioEngine::auditionTakeLane (int trackIndex, int laneId)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked())
            return;
        const auto& own = tracks[static_cast<size_t> (trackIndex)].lanes;
        const auto lane = std::find_if (own.begin(), own.end(), [laneId] (const TakeLane& l) { return l.id == laneId; });
        const auto place = static_cast<size_t> (lane - own.begin());
        for (const int index : editGroupOf (trackIndex))
        {
            const auto& t = tracks[static_cast<size_t> (index)];
            if (laneId != 0 && lane != own.end() && place < t.lanes.size())
                auditioned[t.id] = t.lanes[place].id;
            else
                auditioned.erase (t.id);
        }
        rebuildArrangement();
        sendChangeMessage();
    }

    int StudioEngine::getAuditionedLane (int trackIndex) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return 0;
        const auto& t = tracks[static_cast<size_t> (trackIndex)];
        const auto it = auditioned.find (t.id);
        return it != auditioned.end() && std::any_of (t.lanes.begin(), t.lanes.end(), [&it] (const TakeLane& l) { return l.id == it->second; }) ? it->second : 0;
    }

    bool StudioEngine::keepAsTakeLane (int trackIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || clipsLocked (trackIndex).isNotEmpty())
            return false;
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        std::int64_t end = 0;
        for (const auto& c : t.clips)
            end = std::max (end, c.end());
        if (end <= 0)
            return false;
        pushUndo (u ("Guardar como carril"));
        auto sounding = extractRange (t.clips, 0, end, edgeFadeSamples());
        for (auto& c : sounding)
            c.uid = c.group = 0;
        const int id = nextLaneId (t);
        t.lanes.push_back ({ id, u ("Elegida ") + juce::String (id), std::move (sounding), {} });
        t.controls->viewLanes.store (true);
        changed();
        return true;
    }

    bool StudioEngine::removeTakeLane (int trackIndex, int laneId)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || laneWithId (tracks[static_cast<size_t> (trackIndex)], laneId) == nullptr)
            return false;
        pushUndo (u ("Quitar carril"));
        std::erase_if (tracks[static_cast<size_t> (trackIndex)].lanes, [laneId] (const TakeLane& l) { return l.id == laneId; });
        changed();
        return true;
    }

    bool StudioEngine::removeTakeLanes (int trackIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || tracks[static_cast<size_t> (trackIndex)].lanes.empty())
            return false;
        pushUndo (u ("Quitar los carriles"));
        tracks[static_cast<size_t> (trackIndex)].lanes.clear();
        tracks[static_cast<size_t> (trackIndex)].controls->viewLanes.store (false);
        changed();
        return true;
    }

    void StudioEngine::renameTakeLane (int trackIndex, int laneId, const juce::String& name)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || name.trim().isEmpty())
            return;
        auto* lane = laneWithId (tracks[static_cast<size_t> (trackIndex)], laneId);
        if (lane == nullptr || lane->name == name.trim())
            return;
        pushUndo (u ("Cambiar el nombre del carril"));
        lane->name = name.trim().substring (0, 60);
        dirty = true;
        sendChangeMessage();
    }

    // =====================================================================================
    // Pedales de una toma
    // =====================================================================================
    fx::EffectChain* StudioEngine::getClipChain (int trackIndex, int clipIndex) const { return shareClipChain (trackIndex, clipIndex).get(); }

    std::shared_ptr<fx::EffectChain> StudioEngine::shareClipChain (int trackIndex, int clipIndex) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return nullptr;
        const auto& list = tracks[static_cast<size_t> (trackIndex)].clips;
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (list.size())))
            return nullptr;
        const auto it = clipFx.find (list[static_cast<size_t> (clipIndex)].fx);
        return it != clipFx.end() ? it->second->chain : nullptr;
    }

    fx::EffectChain* StudioEngine::createClipChain (int trackIndex, int clipIndex)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr || t->isMidi())
            return nullptr;
        if (auto* chain = getClipChain (trackIndex, clipIndex))
            return chain;
        // Sin paso de deshacer: una cadena vacía no cambia nada (lo apunta poner el primer pedal)
        auto fx = std::make_shared<ClipFx>();
        if (sampleRate.load() > 0.0)
            fx->chain->prepare (sampleRate.load(), std::min (blockSize.load(), maxChunk));
        const int id = ++lastClipFx;
        clipFx[id] = fx;
        t->clips[static_cast<size_t> (clipIndex)].fx = id;
        return fx->chain.get();
    }

    bool StudioEngine::removeClipChain (int trackIndex, int clipIndex)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr || t->clips[static_cast<size_t> (clipIndex)].fx == 0)
            return false;
        pushUndo (u ("Quitar los pedales de la toma"));
        t->clips[static_cast<size_t> (clipIndex)].fx = 0;
        changed();
        return true;
    }

    void StudioEngine::loadClipChainPreset (int trackIndex, int clipIndex, const juce::XmlElement& chainXml)
    {
        auto* chain = createClipChain (trackIndex, clipIndex);
        if (chain == nullptr)
            return;
        pushUndo (u ("Cargar preset de pedales"));
        chain->clear();
        const int id = tracks[static_cast<size_t> (trackIndex)].clips[static_cast<size_t> (clipIndex)].fx;
        if (auto plugins = chain->restoreBuiltins (chainXml); ! plugins.empty())
            clonedPlugins.plugins.emplace_back (clipFxOwner - id, std::move (plugins));
        changed();
    }

    bool StudioEngine::sharesClipChain (int trackIndex, int clipIndex) const
    {
        if (getClipChain (trackIndex, clipIndex) == nullptr)
            return false;
        const auto& list = tracks[static_cast<size_t> (trackIndex)].clips;
        const int fx = list[static_cast<size_t> (clipIndex)].fx;
        return std::count_if (list.begin(), list.end(), [fx] (const TrackClip& c) { return c.fx == fx; }) > 1;
    }

    bool StudioEngine::separateClipChain (int trackIndex, int clipIndex)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr || ! sharesClipChain (trackIndex, clipIndex))
            return false;
        pushUndo (u ("Separar los pedales de la toma"));
        auto& clip = t->clips[static_cast<size_t> (clipIndex)];
        clip.fx = cloneClipFx (*clipFx.at (clip.fx));
        changed();
        return true;
    }

    void StudioEngine::clipChainChanged()
    {
        changed();
    }

    // =====================================================================================
    // Pedales de una toma (hilo de audio)
    // =====================================================================================
    void StudioEngine::feedClipFx (const RtTrack& t, ClipFx& fx, int n, std::int64_t source, bool canWait) noexcept
    {
        constexpr double halfPi = 1.57079632679489661923;
        float* l = fx.buffer.getWritePointer (0);
        float* r = fx.buffer.getWritePointer (1);
        juce::FloatVectorOperations::clear (l, n);
        juce::FloatVectorOperations::clear (r, n);
        for (const auto& s : t.segments)
            if (s.fx == &fx)
                readSegment (s, l, r, source, n, canWait);
        const int fade = std::max (1, declickLength.load());
        for (int k = 0; k < n && fx.fadeInDone < fade; ++k, ++fx.fadeInDone)
        {
            const auto g = static_cast<float> (std::sin (halfPi * (fx.fadeInDone + 0.5) / fade));
            l[k] *= g;
            r[k] *= g;
        }
        fx.chain->process (l, r, n);
    }

    void StudioEngine::runClipFx (const RtTrack& t, ClipFx& fx, float* left, float* right, int n, std::int64_t source, bool canWait) noexcept
    {
        feedClipFx (t, fx, n, source, canWait);
        const float* l = fx.buffer.getReadPointer (0);
        const float* r = fx.buffer.getReadPointer (1);
        const auto a = juce::FloatVectorOperations::findMinAndMax (l, n), b = juce::FloatVectorOperations::findMinAndMax (r, n);
        const float peak = std::max ({ -a.getStart(), a.getEnd(), -b.getStart(), b.getEnd() });
        fx.silent = peak < silenceLevel ? std::min (fx.silent + n, 1 << 29) : 0;
        fx.last[0] = l[n - 1];
        fx.last[1] = r[n - 1];
        juce::FloatVectorOperations::add (left, l, n);
        juce::FloatVectorOperations::add (right, r, n);
    }

    void StudioEngine::processClipFx (const RtTrack& t, const TempoMap& tempo, float* left, float* right, int n, std::int64_t readPos, bool canWait) noexcept
    {
        if (n <= 0)
            return;
        const double sr = clipsSampleRateRt.load();
        for (const auto& f : t.clipFx)
        {
            auto& fx = *f.fx;
            const auto latency = fx.chain->latencySamples();
            const bool outside = readPos + n <= f.from - latency || readPos >= f.to + static_cast<std::int64_t> (sr * maxClipTailSeconds);
            if (fx.nextRead >= 0 && (fx.nextRead != readPos || outside))
                stopClipFx (fx);                            // un salto: lo que sonaba se apaga y los pedales empiezan de cero
            if (outside)
                continue;
            const auto from = readPos + latency;
            if (fx.nextRead < 0)
            {
                fx.chain->reset();
                fx.silent = 1 << 29;
                fx.fadeInDone = readPos > f.from ? 0 : 1 << 30;
                // Se lee por delante lo que retrasan los pedales, para que la toma suene en su sitio: al arrancar a
                // mitad hay que darles antes ese trozo, y lo que sale mientras no se oye
                if (from > f.from)
                    for (auto at = readPos; at < from;)
                    {
                        const auto count = static_cast<int> (std::min<std::int64_t> (from - at, fx.buffer.getNumSamples()));
                        feedClipFx (t, fx, count, at, canWait);
                        at += count;
                    }
            }
            fx.nextRead = readPos + n;
            const bool feeding = std::any_of (t.segments.begin(), t.segments.end(), [&] (const RtSegment& s)
                                              { return s.fx == &fx && s.start < from + n && s.start + s.length > from; });
            if (! feeding && fx.silent > static_cast<int> (sr * 0.5))
            {
                fx.last[0] = fx.last[1] = 0.0f;
                fx.fadeInDone = 1 << 30;
                continue;                                   // ni entra ni queda nada sonando
            }
            const auto place = transportAt (tempo, readPos);
            fx.chain->setTransport (place.bpm, place.beat);
            runClipFx (t, fx, left, right, n, from, canWait);
        }
    }

    void StudioEngine::stopClipFx (ClipFx& fx) const noexcept
    {
        // Encima de otra parada que aún se apagaba: desde lo que sumaban las dos
        const float still = fx.tailLeft > 0 ? static_cast<float> (fx.tailLeft) / static_cast<float> (std::max (1, declickLength.load())) : 0.0f;
        for (int c = 0; c < 2; ++c)
            fx.tail[c] = fx.last[c] + fx.tail[c] * still;
        fx.tailLeft = std::max (1, declickLength.load());
        fx.last[0] = fx.last[1] = 0.0f;
        fx.nextRead = -1;
    }

    void StudioEngine::stopClipFx (const RtTrack& t) noexcept
    {
        for (const auto& f : t.clipFx)
            if (f.fx->nextRead >= 0)
                stopClipFx (*f.fx);
    }

    void StudioEngine::fadeClipTails (const RtTrack& t, float* left, float* right, int n) noexcept
    {
        const auto fade = static_cast<float> (std::max (1, declickLength.load()));
        for (const auto& f : t.clipFx)
            for (int k = 0; k < n && f.fx->tailLeft > 0; ++k)
            {
                const float g = static_cast<float> (--f.fx->tailLeft) / fade;
                left[k] += f.fx->tail[0] * g;
                right[k] += f.fx->tail[1] * g;
            }
    }
}
