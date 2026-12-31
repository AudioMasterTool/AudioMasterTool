// Arrastrar y soltar en el Estudio: qué encaja en cada sitio, qué se le dice a quien arrastra y qué se hace al soltar.
#include "modules/studio/StudioComponent.h"

#include "core/Paths.h"
#include "fx/EffectChain.h"
#include "modules/studio/StudioDrop.h"

#include <algorithm>
#include <utility>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        using Where = DropPlan::Where;
        using Kind = BrowserItem::Kind;
    }

    bool StudioComponent::isEmptyTrack (int index) const
    {
        const auto& t = studio.getTrack (index);
        return t.takesClips() && t.clips.empty() && t.lanes.empty() && t.missingClips.empty() && ! t.isFrozen();
    }

    bool StudioComponent::knowsDrag (const juce::var& what) const
    {
        return studio.hasProject() && ! studio.isRecording() && ! exporting
               && (BrowserItem::fromVar (what) || TrackDrag::fromVar (what) || PedalDrag::fromVar (what));
    }

    DropPlan StudioComponent::planTrackDrop (const std::vector<int>& ids, int target, double along) const
    {
        DropPlan plan;
        std::vector<int> moving;
        for (const int id : ids)
            if (const int i = studio.trackIndexForId (id); i >= 0)
                moving.push_back (i);
        if (moving.empty())
            return plan;
        if (! juce::isPositiveAndBelow (target, studio.getNumTracks()))
        {
            plan.where = Where::after;
            plan.text = u ("Al final");
            return plan;
        }
        for (const int i : moving)
            if (target >= i && target < studio.endOfFolder (i))
                return plan;                    // encima de sí misma o de algo que lleva dentro
        const auto& t = studio.getTrack (target);
        const bool holds = t.isFolder() || t.isBus();
        // El borde de abajo de una carpeta abierta es ya su interior
        const bool openFolder = holds && studio.isParent (target) && ! t.controls->viewCollapsed.load();
        if (along > 0.25 && (along < 0.75 || openFolder))
        {
            const int id = t.id;
            if (holds && std::all_of (moving.begin(), moving.end(), [&] (int i) { return studio.canSetTrackFolder (i, id); }))
            {
                plan.where = Where::inside;
                plan.text = t.isBus() ? u ("Dentro de ") + t.name + u (" (saldrá por este bus)") : u ("Dentro de ") + t.name;
                return plan;
            }
            if (t.isVca() && std::all_of (moving.begin(), moving.end(), [&] (int i) { return studio.canSetTrackVca (i, id); }))
            {
                plan.where = Where::inside;
                plan.text = u ("Que mande ") + t.name;
                return plan;
            }
        }
        plan.where = along < 0.5 ? Where::before : Where::after;
        plan.text = u ("Mover aquí");
        return plan;
    }

    DropPlan StudioComponent::planDrop (const juce::var& what, int track, double along, std::int64_t position, int clip) const
    {
        DropPlan plan;
        if (! knowsDrag (what))
            return plan;
        const bool master = track == studio::StudioEngine::masterIndex;
        if (const auto tracks = TrackDrag::fromVar (what))
            return master ? plan : planTrackDrop (tracks->ids, track, along);

        const bool known = juce::isPositiveAndBelow (track, studio.getNumTracks());
        const auto takesPedals = [&] { return master || (known && ! studio.getTrack (track).isControl() && ! studio.getTrack (track).isFrozen()); };
        if (const auto pedal = PedalDrag::fromVar (what))
        {
            if (! takesPedals())
                return plan;
            plan.where = Where::track;
            const bool same = pedal->trackId == (master ? 0 : studio.getTrack (track).id);
            plan.text = same ? u ("Mover aquí") : u ("Copiar aquí ") + pedal->name;
            return plan;
        }

        const auto item = *BrowserItem::fromVar (what);
        if (item.isEffect())
        {
            if (! takesPedals())
                return plan;
            const bool onAudio = known && clip >= 0 && ! studio.getTrack (track).isMidi();
            if (onAudio && juce::ModifierKeys::getCurrentModifiers().isAltDown())
            {
                plan.where = Where::clip;
                plan.clip = clip;
                plan.text = u ("Solo en esta toma: ") + item.name;
                return plan;
            }
            plan.where = Where::track;
            plan.text = u ("Añadir a los pedales: ") + item.name + (onAudio ? u ("  (Alt: solo a esta toma)") : juce::String());
            return plan;
        }
        if (master)
            return plan;
        if (item.kind == Kind::file || item.kind == Kind::rhythm)
            plan.position = std::max<std::int64_t> (0, position);
        if (! known || ! canUseItem (item, track))
        {
            if (! canUseItem (item, -1))
                return plan;
            plan.where = Where::newTrack;
            plan.text = u ("Pista nueva");
            return plan;
        }
        plan.where = Where::track;
        const auto chosen = static_cast<int> (chosenTracks (track).size());
        switch (item.kind)
        {
            case Kind::builtin:
            case Kind::instrument:   plan.text = u ("Que suene con ") + item.name; break;
            case Kind::input:
            case Kind::system:
            case Kind::drumMachine:  plan.text = u ("Que grabe de ") + item.name; break;
            case Kind::trackPreset:  plan.text = u ("Poner el preset ") + item.name; break;
            case Kind::bus:          plan.text = u ("Que salga por un bus nuevo"); break;
            case Kind::folder:       plan.text = chosen > 1 ? u ("Meter las pistas elegidas en una carpeta nueva") : u ("Meterla en una carpeta nueva"); break;
            case Kind::vca:          plan.text = chosen > 1 ? u ("Que un VCA nuevo mande en las pistas elegidas") : u ("Que un VCA nuevo mande en ella"); break;
            case Kind::rhythm:
            case Kind::file:         plan.text = u ("Poner aquí"); break;
            case Kind::effect:
            case Kind::effectPlugin: break;
        }
        return plan;
    }

    void StudioComponent::dropTracks (const std::vector<int>& ids, int target, DropPlan::Where where)
    {
        // Las que van dentro de otra que también se mueve ya van con ella
        std::vector<int> moving;
        for (int i = 0; i < studio.getNumTracks(); ++i)
        {
            const int id = studio.getTrack (i).id;
            const auto isMoved = [&ids] (int other) { return std::find (ids.begin(), ids.end(), other) != ids.end(); };
            bool carried = false;
            for (int folder = studio.getTrack (i).folder; folder != 0 && ! carried;)
            {
                carried = isMoved (folder);
                const int parent = studio.trackIndexForId (folder);
                folder = parent >= 0 ? studio.getTrack (parent).folder : 0;
            }
            if (isMoved (id) && ! carried)
                moving.push_back (id);
        }
        if (moving.empty())
            return;
        const bool atEnd = ! juce::isPositiveAndBelow (target, studio.getNumTracks());
        int beside = atEnd ? 0 : studio.getTrack (target).id;
        const bool isVca = ! atEnd && studio.getTrack (target).isVca();
        studio.asOneUndo ([&]
        {
            for (const int id : moving)
            {
                const int from = studio.trackIndexForId (id);
                if (atEnd)
                {
                    int last = studio.getNumTracks() - 1;
                    while (studio.getTrack (last).folder != 0)
                        last = studio.trackIndexForId (studio.getTrack (last).folder);
                    studio.placeTrack (from, last, true);
                }
                else if (where == Where::inside && isVca)
                    studio.setTrackVca (from, beside);
                else if (where == Where::inside)
                    studio.setTrackFolder (from, beside);
                else
                {
                    studio.placeTrack (from, studio.trackIndexForId (beside), where == Where::after);
                    if (where == Where::after)
                        beside = id;            // la siguiente, detrás de esta
                }
            }
        });
        followSelectedTrack();
    }

    void StudioComponent::drop (const juce::var& what, int track, const DropPlan& plan, int at)
    {
        if (! plan.valid() || ! knowsDrag (what))
            return;
        if (const auto tracks = TrackDrag::fromVar (what))
        {
            dropTracks (tracks->ids, track, plan.where);
            return;
        }
        if (const auto pedal = PedalDrag::fromVar (what))
        {
            const int from = pedal->trackId == 0 ? studio::StudioEngine::masterIndex : studio.trackIndexForId (pedal->trackId);
            if (pedal->trackId == 0 || from >= 0)
                studio.dropPedal (from, pedal->uid, track, at);
            return;
        }
        const auto item = *BrowserItem::fromVar (what);
        if (plan.where == Where::clip)
        {
            openClipEffects (track, plan.clip);
            if (clipBoard == nullptr)
                return;
            if (item.kind == Kind::effect) clipBoard->addBuiltin (item.id);
            else                           clipBoard->addPlugin (item.id, item.name);
            return;
        }
        useItem (item, plan.where == Where::newTrack ? -1 : track, std::max<std::int64_t> (0, plan.position), at);
    }

    void StudioComponent::dropFiles (const juce::StringArray& files, int track, std::int64_t position)
    {
        std::vector<juce::File> media;
        for (const auto& f : files)
            if (const auto file = fileFromPath (f); BrowserPanel::isMediaFile (file))
                media.push_back (file);
        for (const auto& file : media)
        {
            BrowserItem item;
            item.id = file.getFullPathName();
            item.name = file.getFileNameWithoutExtension();
            // Uno solo, en la pista en la que se suelta; varios, cada uno en la suya: encima se taparían
            useItem (item, media.size() == 1 && canUseItem (item, track) ? track : -1, position);
        }
    }

    void StudioComponent::dragTracks (int index, juce::Component& from)
    {
        if (isDragAndDropActive() || studio.isRecording() || exporting || ! juce::isPositiveAndBelow (index, studio.getNumTracks()))
            return;
        TrackDrag drag;
        const auto chosen = chosenTracks (index);
        for (const int i : chosen)
            drag.ids.push_back (studio.getTrack (i).id);
        startDragging (drag.toVar(), &from, dragImage (chosen.size() > 1 ? juce::String (static_cast<int> (chosen.size())) + u (" pistas") : studio.getTrack (index).name));
    }

    void StudioComponent::followSelectedTrack()
    {
        const int now = studio.trackIndexForId (selectedTrackId);
        if (now < 0 || now == selectedTrack)
            return;
        selectedTrack = now;
        showChainOf (now);
        refreshTrackLooks();
    }

    void StudioComponent::scrollWhileDragging()
    {
        if (! isDragAndDropActive())
            return;
        if (const auto p = viewport.getMouseXYRelative(); viewport.getLocalBounds().contains (p))
            viewport.autoScroll (p.x, p.y, 26, 12);
        if (mixer != nullptr && mixer->isVisible())
            mixer->scrollWhileDragging();
    }
}
