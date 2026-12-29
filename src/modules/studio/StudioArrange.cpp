// Elegir varias tomas o varias pistas, agruparlas, ripple, carriles de tomas, carpetas, VCA y los pedales de una toma.
#include "modules/studio/StudioComponent.h"

#include "fx/EffectChain.h"
#include "modules/studio/StudioControls.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr const char* rippleKey = "studio.ripple";
        bool holds (const std::vector<int>& list, int value) { return std::find (list.begin(), list.end(), value) != list.end(); }
    }

    // =====================================================================================
    // Varias tomas
    // =====================================================================================
    std::vector<int> StudioComponent::linkedClips (int uid) const
    {
        std::vector<int> all { uid };
        const auto at = studio.findClip (uid);
        if (at.track < 0)
            return all;
        // Las que van a la vez en las pistas con la edición enlazada (una batería con varios micrófonos)
        const auto clip = studio.getTrack (at.track).clips[static_cast<size_t> (at.clip)];
        const auto margin = secondsToSamples (0.01);
        for (const int t : studio.editGroupOf (at.track))
            if (t != at.track && ! studio.getTrack (t).isFrozen())
                for (const auto& c : studio.getTrack (t).clips)
                    if (std::abs (c.start - clip.start) <= margin && std::abs (c.length - clip.length) <= margin && ! holds (all, c.uid))
                        all.push_back (c.uid);
        return studio.withGroups (all);
    }

    bool StudioComponent::isClipSelected (int uid) const { return uid != 0 && holds (selectedClips, uid); }

    void StudioComponent::focusClip (int track, int clip)
    {
        if (track != selectedTrack)
            focusTrack (track);
        selectedClip = clip;
        primaryClip = clip >= 0 ? studio.getTrack (track).clips[static_cast<size_t> (clip)].uid : 0;
        repaintTracks();
    }

    void StudioComponent::selectClip (int track, int clip)
    {
        if (! juce::isPositiveAndBelow (track, studio.getNumTracks()))
            return;
        if (! juce::isPositiveAndBelow (clip, static_cast<int> (studio.getTrack (track).clips.size())))
            clip = -1;
        selectedTracks.clear();
        focusClip (track, clip);
        selectedClips = clip >= 0 ? linkedClips (primaryClip) : std::vector<int> {};
    }

    void StudioComponent::toggleClip (int track, int clip)
    {
        const int uid = studio.getTrack (track).clips[static_cast<size_t> (clip)].uid;
        const auto linked = linkedClips (uid);
        clearSelection();
        if (! isClipSelected (uid))
        {
            for (const int other : linked)
                if (! holds (selectedClips, other))
                    selectedClips.push_back (other);
            focusClip (track, clip);
            return;
        }
        std::erase_if (selectedClips, [&linked] (int other) { return holds (linked, other); });
        if (holds (linked, primaryClip))
            primaryClip = 0;
        syncClipSelection();
    }

    void StudioComponent::extendClips (int anchor, int track, int clip)
    {
        const auto from = studio.findClip (anchor);
        if (from.track < 0)
        {
            selectClip (track, clip);
            return;
        }
        const auto a = studio.getTrack (from.track).clips[static_cast<size_t> (from.clip)];
        const auto b = studio.getTrack (track).clips[static_cast<size_t> (clip)];
        const auto start = std::min (a.start, b.start), end = std::max (a.end(), b.end());
        selectedClips.clear();
        for (int t = std::min (from.track, track); t <= std::max (from.track, track); ++t)
            if (! studio.getTrack (t).isFrozen())
                for (const auto& c : studio.getTrack (t).clips)
                    if (c.start < end && c.end() > start)
                        for (const int uid : linkedClips (c.uid))
                            if (! holds (selectedClips, uid))
                                selectedClips.push_back (uid);
        focusClip (track, clip);
    }

    void StudioComponent::syncClipSelection()
    {
        std::erase_if (selectedClips, [this] (int uid) { return studio.findClip (uid).track < 0; });
        auto at = studio.findClip (primaryClip);
        if (at.track < 0 && ! selectedClips.empty())
            at = studio.findClip (primaryClip = selectedClips.back());
        if (at.track < 0)
        {
            primaryClip = 0;
            selectedClip = -1;
        }
        else
        {
            if (at.track != selectedTrack)
                focusTrack (at.track);
            selectedClip = at.clip;
        }
        std::erase_if (selectedTracks, [this] (int id) { return studio.trackIndexForId (id) < 0; });
        repaintTracks();
    }

    void StudioComponent::selectClipsStartingAt (std::int64_t at, const std::vector<int>& before)
    {
        // Lo nuevo (pegado, partido) no tenía identidad antes
        selectedClips.clear();
        primaryClip = 0;
        for (int t = 0; t < studio.getNumTracks(); ++t)
            for (const auto& c : studio.getTrack (t).clips)
                if (c.start >= at && ! holds (before, c.uid))
                    selectedClips.push_back (c.uid);
        // Con lo que va agrupado con ellas y ya estaba
        for (const int uid : std::vector<int> (selectedClips))
            for (const int other : studio.withGroups ({ uid }))
                if (! holds (selectedClips, other))
                    selectedClips.push_back (other);
        if (! selectedClips.empty())
            primaryClip = selectedClips.front();
        syncClipSelection();
    }

    void StudioComponent::selectPasted (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to, const std::vector<int>& before)
    {
        // Con ripple, los trozos que se han partido para hacer sitio también son nuevos, pero quedan fuera de ese tramo
        selectedClips.clear();
        primaryClip = 0;
        for (int t = std::max (0, firstTrack); t <= std::min (lastTrack, studio.getNumTracks() - 1); ++t)
            for (const auto& c : studio.getTrack (t).clips)
                if (c.start >= from && c.end() <= to && ! holds (before, c.uid))
                    selectedClips.push_back (c.uid);
        if (! selectedClips.empty())
            primaryClip = selectedClips.front();
        syncClipSelection();
    }

    std::vector<int> StudioComponent::allClips() const
    {
        std::vector<int> all;
        for (int t = 0; t < studio.getNumTracks(); ++t)
            for (const auto& c : studio.getTrack (t).clips)
                all.push_back (c.uid);
        return all;
    }

    // =====================================================================================
    // Varias pistas
    // =====================================================================================
    bool StudioComponent::isTrackSelected (int index) const
    {
        return index == selectedTrack || selectedTracks.count (studio.getTrack (index).id) != 0;
    }

    std::vector<int> StudioComponent::chosenTracks (int index) const
    {
        std::vector<int> out;
        if (juce::isPositiveAndBelow (index, studio.getNumTracks()) && ! isTrackSelected (index))
            return { index };
        for (int i = 0; i < studio.getNumTracks(); ++i)
            if (isTrackSelected (i))
                out.push_back (i);
        return out;
    }

    void StudioComponent::selectTracksWith (int index, const juce::ModifierKeys& mods)
    {
        if (! juce::isPositiveAndBelow (index, studio.getNumTracks()) || ! juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks())
            || ! (mods.isCommandDown() || mods.isShiftDown()))
        {
            selectTrack (index);
            return;
        }
        auto chosen = selectedTracks;
        chosen.insert (studio.getTrack (selectedTrack).id);
        const int id = studio.getTrack (index).id;
        int focus = index;
        if (mods.isShiftDown())
        {
            for (int i = std::min (index, selectedTrack); i <= std::max (index, selectedTrack); ++i)
                if (! studio.isInClosedFolder (i))
                    chosen.insert (studio.getTrack (i).id);
        }
        else if (chosen.count (id) == 0)
            chosen.insert (id);
        else if (chosen.size() > 1)
        {
            chosen.erase (id);
            focus = index == selectedTrack ? studio.trackIndexForId (*chosen.begin()) : selectedTrack;
        }
        selectTrack (focus);
        selectedTracks = std::move (chosen);
        refreshTrackLooks();
    }

    // =====================================================================================
    // Ripple
    // =====================================================================================
    void StudioComponent::setUpArrange()
    {
        ripple = static_cast<Ripple> (juce::jlimit (0, 2, settings.getIntValue (rippleKey, 0)));
        rippleButton.setWantsKeyboardFocus (false);
        rippleButton.onClick = [this] { showRippleMenu(); };
        addAndMakeVisible (rippleButton);
        setRipple (ripple);
    }

    void StudioComponent::setRipple (Ripple r)
    {
        ripple = r;
        settings.setValue (rippleKey, static_cast<int> (r));
        ui::setPrimary (rippleButton, r != Ripple::off);
        rippleButton.setTooltip (rippleHelp());
    }

    juce::String StudioComponent::rippleHelp() const
    {
        const auto now = ripple == Ripple::off ? u ("Ripple apagado: lo de después no se mueve")
                       : ripple == Ripple::track ? u ("Ripple en la pista: lo de después de la misma pista se acerca o se aleja")
                                                 : u ("Ripple en todo: lo de después de todas las pistas se acerca o se aleja, y los marcadores");
        const auto key = shortcuts.text (StudioCommand::ripple);
        return now + (key.isNotEmpty() ? " (" + key + ")" : juce::String());
    }

    void StudioComponent::addRippleItems (juce::PopupMenu& m)
    {
        std::weak_ptr<bool> weak = alive;
        const char* names[] { "Apagado: lo de después no se mueve", "En la pista: lo de después se acerca o se aleja", "En todas las pistas, con los marcadores" };
        for (int i = 0; i < 3; ++i)
            m.addItem (u (names[i]), true, static_cast<int> (ripple) == i, [this, weak, i]
            {
                if (weak.lock() != nullptr)
                    setRipple (static_cast<Ripple> (i));
            });
    }

    void StudioComponent::showRippleMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader (u ("Al borrar, mover, recortar o pegar (ripple)"));
        addRippleItems (m);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rippleButton));
    }

    // =====================================================================================
    // Agrupar
    // =====================================================================================
    void StudioComponent::groupChosen()
    {
        if (studio.isRecording())
            return;
        if (selectedClips.size() > 1)
        {
            studio.groupClips (selectedClips);
            return;
        }
        if (const auto tracks = chosenTracks(); tracks.size() > 1)
        {
            newTrackGroup (tracks);
            return;
        }
        showWarnings ({ u ("Para agrupar, elige antes varias tomas o varias pistas: con Ctrl, una a una; con Mayús, de una a otra.") });
    }

    void StudioComponent::ungroupChosen()
    {
        if (studio.isRecording())
            return;
        if (! selectedClips.empty())
        {
            if (studio.ungroupClips (selectedClips) && primaryClip != 0)
                selectedClips = linkedClips (primaryClip);
            repaintTracks();
            return;
        }
        if (juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()))
            if (const int group = studio.getTrack (selectedTrack).group; group != 0)
                studio.removeGroup (group);
    }

    void StudioComponent::newTrackGroup (const std::vector<int>& tracks)
    {
        std::vector<int> ids;
        for (const int t : tracks)
            ids.push_back (studio.getTrack (t).id);
        askName (u ("Grupo de pistas"), u ("Se enlazan el volumen (guardando la diferencia), el silencio, el solo, elegir tomas y elegir carriles."),
                 u ("Grupo ") + juce::String (static_cast<int> (studio.getGroups().size()) + 1), u ("Agrupar"), [this, ids] (const juce::String& name)
        {
            std::vector<int> indexes;
            for (const int id : ids)
                if (const int t = studio.trackIndexForId (id); t >= 0)
                    indexes.push_back (t);
            studio.createGroup (name, indexes);
        });
    }

    // =====================================================================================
    // Menú de varias tomas
    // =====================================================================================
    void StudioComponent::showClipsMenu (std::int64_t clickPosition, std::function<void()> onlyThis)
    {
        const auto uids = selectedClips;
        const auto grouped = [this] (int uid) { const auto at = studio.findClip (uid); return at.track >= 0 && studio.getTrack (at.track).clips[static_cast<size_t> (at.clip)].group != 0; };
        std::weak_ptr<bool> weak = alive;
        const auto act = [this, weak] (std::function<void()> fn) { return [this, weak, fn = std::move (fn)] { if (weak.lock() != nullptr && ! studio.isRecording()) fn(); }; };
        juce::PopupMenu m;
        m.addSectionHeader (juce::String (static_cast<int> (uids.size())) + u (" tomas elegidas"));
        m.addItem (withKey ("Copiar (Ctrl+C)", StudioCommand::copy), act ([this] { copySelection(); }));
        m.addItem (withKey ("Cortar (Ctrl+X)", StudioCommand::cut), act ([this] { cutSelection(); }));
        m.addItem (withKey ("Duplicar detrás (Ctrl+D)", StudioCommand::duplicate), act ([this] { duplicateSelection(); }));
        m.addItem (withKey ("Borrar (Supr)", StudioCommand::remove), act ([this] { deleteSelection(); }));
        m.addSeparator();
        m.addItem (u ("Dividir aquí"), act ([this, clickPosition] { splitSelectedAt (clickPosition); }));
        m.addItem (withKey ("Dividir en el cursor (S)", StudioCommand::split), act ([this] { splitAtPlayhead(); }));
        m.addSeparator();
        m.addItem (withKey ("Agrupar tomas (Ctrl+G)", StudioCommand::group), act ([this] { groupChosen(); }));
        m.addItem (withKey ("Desagrupar tomas (Ctrl+Mayús+G)", StudioCommand::ungroup), std::any_of (uids.begin(), uids.end(), grouped), false, act ([this] { ungroupChosen(); }));
        juce::PopupMenu gain;
        for (const float db : { 6.0f, 3.0f, 1.0f, -1.0f, -3.0f, -6.0f })
            gain.addItem ((db > 0.0f ? "+" : "") + juce::String (static_cast<int> (db)) + " dB", act ([this, uids, db] { studio.changeClipsGain (uids, db); }));
        m.addSubMenu (u ("Subir o bajar el volumen de todas"), gain);
        m.addSeparator();
        m.addItem (u ("Solo esta toma: más opciones..."), act (std::move (onlyThis)));
        m.showMenuAsync (juce::PopupMenu::Options());
    }

    bool StudioComponent::splitSelectedAt (std::int64_t at)
    {
        const auto before = allClips();
        if (studio.splitClips (selectedClips, at) == 0)
            return false;
        selectClipsStartingAt (at, before);
        return true;
    }

    // =====================================================================================
    // Carriles de tomas
    // =====================================================================================
    void StudioComponent::showTakeLanes (int index, bool show)
    {
        if (! juce::isPositiveAndBelow (index, studio.getNumTracks()) || studio.isRecording())
            return;
        const auto& t = studio.getTrack (index);
        if (! t.takesClips())
            return;
        if (show && t.lanes.empty() && ! studio.createTakeLanes (index))
        {
            showWarnings ({ t.isFrozen() ? u ("La pista está congelada: descongélala para cambiar sus tomas o sus pedales.")
                                         : u ("La pista no tiene tomas que repartir. Graba varias pasadas y cada una tendrá su carril.") });
            return;
        }
        if (! show)
            studio.auditionTakeLane (index, 0);
        t.controls->viewLanes.store (show);
        studio.markDirty();
        syncLaneRows();
        resized();
    }

    void StudioComponent::addLaneItems (juce::PopupMenu& m, int index)
    {
        const auto& t = studio.getTrack (index);
        std::weak_ptr<bool> weak = alive;
        const int id = t.id;
        const auto act = [this, weak, id] (std::function<void (int)> fn)
        {
            return [this, weak, id, fn = std::move (fn)]
            {
                if (weak.lock() == nullptr || studio.isRecording())
                    return;
                if (const int now = studio.trackIndexForId (id); now >= 0)
                    fn (now);
            };
        };
        const bool open = t.controls->viewLanes.load() && ! t.lanes.empty(), busy = studio.isRecording() || exporting;
        m.addItem (open ? u ("Ocultar los carriles") : t.lanes.empty() ? u ("Repartir las tomas en carriles") : u ("Ver los carriles"),
                   ! busy && (! t.lanes.empty() || (! t.clips.empty() && ! t.isFrozen())), false, act ([this, open] (int i) { showTakeLanes (i, ! open); }));
        m.addItem (u ("Guardar lo que suena como otro carril"), ! busy && ! t.clips.empty() && ! t.isFrozen(), false, act ([this] (int i) { studio.keepAsTakeLane (i); }));
        m.addItem (u ("Quitar los carriles (queda lo que suena)"), ! busy && ! t.lanes.empty(), false, act ([this] (int i) { studio.removeTakeLanes (i); }));
    }

    // =====================================================================================
    // Carpeta, VCA y grupo de una pista
    // =====================================================================================
    void StudioComponent::toggleFolder (int index)
    {
        if (! juce::isPositiveAndBelow (index, studio.getNumTracks()) || ! studio.isParent (index))
            return;
        auto& closed = studio.getControls (index).viewCollapsed;
        closed.store (! closed.load());
        studio.markDirty();
        if (closed.load() && juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()) && studio.isInClosedFolder (selectedTrack))
            selectTrack (index);
        resized();
        refreshTrackLooks();
        if (mixer != nullptr)
            mixer->refresh();
    }

    void StudioComponent::addArrangeItems (juce::PopupMenu& m, int index)
    {
        const auto& t = studio.getTrack (index);
        const bool idle = ! studio.isRecording() && ! exporting;
        const auto chosen = chosenTracks (index);
        std::vector<int> ids;
        for (const int i : chosen)
            ids.push_back (studio.getTrack (i).id);
        std::weak_ptr<bool> weak = alive;
        const auto act = [this, weak] (std::function<void()> fn) { return [this, weak, fn = std::move (fn)] { if (weak.lock() != nullptr && ! studio.isRecording()) fn(); }; };
        const auto indexesOf = [this] (const std::vector<int>& list)
        {
            std::vector<int> out;
            for (const int id : list)
                if (const int i = studio.trackIndexForId (id); i >= 0)
                    out.push_back (i);
            return out;
        };
        const auto many = chosen.size() > 1 ? " (" + juce::String (static_cast<int> (chosen.size())) + u (" pistas elegidas)") : juce::String();

        juce::PopupMenu folder;
        folder.addItem (u ("Carpeta nueva con ella") + many, idle && studio.getNumTracks() < studio::StudioEngine::maxTracks, false,
                        act ([this, ids, indexesOf] { makeFolder (indexesOf (ids)); }));
        juce::PopupMenu vca;
        vca.addItem (u ("VCA nuevo que mande en ella") + many, idle && studio.getNumTracks() < studio::StudioEngine::maxTracks, false,
                     act ([this, ids, indexesOf] { makeVca (indexesOf (ids)); }));
        bool folderLine = false, vcaLine = false;
        for (int i = 0; i < studio.getNumTracks(); ++i)
        {
            const auto& other = studio.getTrack (i);
            const int target = other.id;
            const auto each = [this, ids, target, act] (bool isFolder)
            {
                return act ([this, ids, target, isFolder]
                {
                    forTracks (ids, [this, target, isFolder] (int at)
                    {
                        if (isFolder) studio.setTrackFolder (at, target);
                        else          studio.setTrackVca (at, target);
                    });
                });
            };
            const auto fits = [&] (auto&& test) { return std::any_of (chosen.begin(), chosen.end(), test); };
            if (other.isFolder() || other.isBus())
            {
                if (! std::exchange (folderLine, true))
                    folder.addSeparator();
                folder.addItem ((other.isBus() ? u ("Dentro del bus ") : u ("Dentro de ")) + other.name,
                                idle && fits ([&] (int c) { return studio.getTrack (c).folder != target && studio.canSetTrackFolder (c, target); }), t.folder == target, each (true));
            }
            else if (other.isVca())
            {
                if (! std::exchange (vcaLine, true))
                    vca.addSeparator();
                vca.addItem (u ("Que mande ") + other.name, idle && fits ([&] (int c) { return studio.getTrack (c).vca != target && studio.canSetTrackVca (c, target); }), t.vca == target, each (false));
            }
        }
        const auto none = [&] (bool isFolder)
        {
            return act ([this, ids, isFolder]
            {
                forTracks (ids, [this, isFolder] (int at)
                {
                    if (isFolder) studio.setTrackFolder (at, 0);
                    else          studio.setTrackVca (at, 0);
                });
            });
        };
        folder.addSeparator();
        folder.addItem (u ("Sacarla de la carpeta"), idle && t.folder != 0, false, none (true));
        vca.addSeparator();
        vca.addItem (u ("Que no siga a ningún VCA"), idle && t.vca != 0, false, none (false));
        if (studio.isParent (index))
        {
            const int id = t.id;
            m.addItem (t.controls->viewCollapsed.load() ? u ("Abrir la carpeta") : u ("Cerrar la carpeta"), true, false, act ([this, id] { toggleFolder (studio.trackIndexForId (id)); }));
        }
        m.addSubMenu (u ("Carpeta"), folder);
        m.addSubMenu (u ("VCA (un mando para varias pistas)"), vca);

        juce::PopupMenu group;
        group.addItem (u ("Grupo nuevo con las pistas elegidas"), idle && chosen.size() > 1, false,
                       act ([this, ids, indexesOf] { if (const auto list = indexesOf (ids); list.size() > 1) newTrackGroup (list); }));
        if (chosen.size() < 2)
            group.addItem (u ("(elige varias con Ctrl o Mayús en sus nombres)"), false, false, nullptr);
        if (! studio.getGroups().empty())
            group.addSeparator();
        for (const auto& g : studio.getGroups())
        {
            const int gid = g.id;
            juce::PopupMenu::Item item (u ("En el grupo ") + g.name);
            item.isTicked = t.group == gid;
            item.isEnabled = idle;
            item.colour = groupColour (gid).brighter (0.3f);
            item.itemID = -1;
            item.action = act ([this, ids, gid]
            {
                forTracks (ids, [this, gid] (int at) { studio.setTrackGroup (at, gid); });
            });
            group.addItem (std::move (item));
        }
        group.addSeparator();
        group.addItem (u ("Sacarla del grupo"), idle && t.group != 0, false, act ([this, ids]
        {
            forTracks (ids, [this] (int at) { studio.setTrackGroup (at, 0); });
        }));
        if (const auto* g = studio.findGroup (t.group))
        {
            const auto edited = [this, act, g] (auto change)
            {
                return act ([this, change, id = g->id]
                {
                    if (const auto* now = studio.findGroup (id))
                    {
                        auto copy = *now;
                        change (copy);
                        studio.setGroup (copy);
                    }
                });
            };
            group.addSectionHeader (g->name);
            group.addItem (u ("Enlazar volumen, silencio y solo"), idle, g->linkMix, edited ([] (studio::TrackGroup& c) { c.linkMix = ! c.linkMix; }));
            group.addItem (u ("Enlazar la edición (elegir tomas y carriles)"), idle, g->linkEdit, edited ([] (studio::TrackGroup& c) { c.linkEdit = ! c.linkEdit; }));
            group.addItem (u ("Cambiar el nombre del grupo..."), idle, false, act ([this, id = g->id, name = g->name]
            {
                askName (u ("Grupo de pistas"), {}, name, u ("Cambiar"), [this, id] (const juce::String& text)
                {
                    if (const auto* now = studio.findGroup (id))
                    {
                        auto copy = *now;
                        copy.name = text;
                        studio.setGroup (copy);
                    }
                });
            }));
            group.addItem (u ("Deshacer el grupo"), idle, false, act ([this, id = g->id] { studio.removeGroup (id); }));
        }
        if (! studio.getGroups().empty())
        {
            group.addSeparator();
            group.addItem (u ("Grupos encendidos (apágalos para mover una pista sola)"), true, studio.areGroupsActive(), act ([this] { studio.setGroupsActive (! studio.areGroupsActive()); }));
        }
        m.addSubMenu (u ("Grupo"), group);
    }

    void StudioComponent::forTracks (const std::vector<int>& ids, const std::function<void (int index)>& edit)
    {
        studio.asOneUndo ([&]
        {
            for (const int id : ids)
                if (const int at = studio.trackIndexForId (id); at >= 0)
                    edit (at);
        });
    }

    void StudioComponent::makeFolder (const std::vector<int>& indexes)
    {
        const int made = studio.addFolder (u ("Carpeta ") + juce::String (1 + countTracks (studio::TrackSource::folder)), indexes);
        if (made < 0)
            return;
        selectTrack (made);
        revealTrack (made);
    }

    void StudioComponent::makeVca (const std::vector<int>& indexes)
    {
        const int made = studio.addVca ("VCA " + juce::String (1 + countTracks (studio::TrackSource::vca)), indexes);
        if (made < 0)
            return;
        selectTrack (made);
        revealTrack (made);
    }

    int StudioComponent::countTracks (studio::TrackSource source) const
    {
        int count = 0;
        for (int i = 0; i < studio.getNumTracks(); ++i)
            count += studio.getTrack (i).source == source ? 1 : 0;
        return count;
    }

    // =====================================================================================
    // Pedales de una toma
    // =====================================================================================
    void StudioComponent::openClipEffects (int trackIndex, int clipIndex)
    {
        const auto chain = studio.createClipChain (trackIndex, clipIndex) != nullptr ? studio.shareClipChain (trackIndex, clipIndex) : nullptr;
        if (chain == nullptr)
            return;
        clipEffects = studio.getTrack (trackIndex).clips[static_cast<size_t> (clipIndex)].uid;
        clipEffectsWindow.reset();
        auto* board = new PedalboardComponent (studio, libraryManager);
        board->setSize (980, 330);
        board->setCollapsible (false);
        clipEffectsChain = nullptr;
        juce::Component::SafePointer<StudioComponent> safe (this);
        clipEffectsWindow = makeToolWindow (board, u ("Pedales de la toma"), [safe]
        {
            juce::MessageManager::callAsync ([safe]
            {
                if (safe != nullptr)
                    safe->closeClipEffects();
            });
        });
        clipBoard = board;
        syncClipEffects();
    }

    void StudioComponent::closeClipEffects()
    {
        if (clipBoard != nullptr)
            clipBoard->detach();
        clipEffectsWindow.reset();
        clipEffectsChain = nullptr;
        clipEffects = 0;
    }

    void StudioComponent::syncClipEffects()
    {
        if (clipBoard == nullptr)
            return;
        const auto at = studio.findClip (clipEffects);
        const auto chain = at.track >= 0 && ! studio.getTrack (at.track).isFrozen() ? studio.shareClipChain (at.track, at.clip) : nullptr;
        if (chain == nullptr)
        {
            closeClipEffects();         // la toma ya no está, o se ha deshecho ponerle pedales
            return;
        }
        if (chain == clipEffectsChain)
        {
            clipBoard->refreshIfChanged();
            return;
        }
        clipEffectsChain = chain;
        const auto& track = studio.getTrack (at.track);
        const auto clip = studio.getClip (track.clips[static_cast<size_t> (at.clip)].clipId);
        PedalboardComponent::External e;
        e.keep = chain;
        e.chain = chain.get();
        e.description = (clip != nullptr ? clip->file.getFileNameWithoutExtension() : juce::String()) + juce::String::fromUTF8 (" · ") + track.name + juce::String::fromUTF8 (" · ")
                        + (studio.sharesClipChain (at.track, at.clip) ? u ("los comparte con los otros trozos de la misma toma") : u ("van antes que los de la pista"));
        e.sampleRate = [this] { return studio.getSampleRate(); };
        e.changed = [this] { studio.markDirty(); };
        e.structureChanged = [this] { studio.clipChainChanged(); };
        e.beforeChange = [this, id = clipEffects] (const juce::String& key, const juce::String& description)
        {
            studio.beginMixerChange (key.isEmpty() ? key : "clipfx." + juce::String (id) + "." + key, description);
        };
        e.loadPreset = [this, id = clipEffects] (const juce::XmlElement& xml)
        {
            if (const auto now = studio.findClip (id); now.track >= 0)
                studio.loadClipChainPreset (now.track, now.clip, xml);
        };
        clipBoard->setExternal (std::move (e));
    }

    void StudioComponent::addClipEffectItems (juce::PopupMenu& m, int trackIndex, int clipIndex)
    {
        const auto* chain = studio.getClipChain (trackIndex, clipIndex);
        const int uid = studio.getTrack (trackIndex).clips[static_cast<size_t> (clipIndex)].uid;
        std::weak_ptr<bool> weak = alive;
        const auto act = [this, weak, uid] (std::function<void (int, int)> fn)
        {
            return [this, weak, uid, fn = std::move (fn)]
            {
                if (weak.lock() == nullptr || studio.isRecording())
                    return;
                if (const auto at = studio.findClip (uid); at.track >= 0)
                    fn (at.track, at.clip);
            };
        };
        const bool any = chain != nullptr && chain->size() > 0;
        m.addItem (u ("Pedales de la toma...") + (any ? "  (" + juce::String (chain->size()) + ")" : juce::String()), act ([this] (int t, int c) { openClipEffects (t, c); }));
        if (any)
        {
            if (studio.sharesClipChain (trackIndex, clipIndex))
                m.addItem (u ("Que este trozo tenga sus propios pedales"), act ([this] (int t, int c) { studio.separateClipChain (t, c); }));
            m.addItem (u ("Quitar los pedales de la toma"), act ([this] (int t, int c) { studio.removeClipChain (t, c); }));
        }
    }
}
