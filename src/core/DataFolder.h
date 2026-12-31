#pragma once

#include "core/Paths.h"

#include <juce_core/juce_core.h>

#include <mutex>

/**
    Dónde se guardan las cosas del usuario (canciones, instrumentos, exportaciones...) y lo que pesa del propio
    programa (modelos de IA, voces, copias de lectura).

    De serie, lo primero va en Documentos/AudioMasterTool y lo segundo en la carpeta de datos del programa. Si el
    usuario elige otra carpeta, todo va dentro de ella; lo que ya estaba en las anteriores se queda allí y se sigue
    encontrando. Los ajustes, los registros y las actualizaciones a medio bajar siguen en la carpeta de datos.

    La elección se guarda en un archivo de texto aparte (y no en los ajustes) porque la leen también la línea de
    órdenes y el servidor MCP, y la escribe el instalador: la primera línea es la carpeta (vacía: la de siempre) y
    las demás, las que se usaron antes.
*/
namespace amt::folders
{
    namespace detail
    {
        struct State
        {
            std::mutex lock;
            juce::File store;                    // solo en las pruebas: otro archivo donde guardarlo
            bool loaded = false;
            juce::File chosen;                   // juce::File(): la de siempre
            juce::Array<juce::File> previous;
        };

        inline State& state()
        {
            static State s;
            return s;
        }

        inline juce::File appData (bool local)
        {
           #if JUCE_WINDOWS
            const auto base = juce::File::getSpecialLocation (local ? juce::File::windowsLocalAppData : juce::File::userApplicationDataDirectory);
           #else
            juce::ignoreUnused (local);
            const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
           #endif
            return base.getChildFile ("AudioMasterTool");
        }

        inline juce::File storeFile (const State& s)
        {
            return s.store != juce::File() ? s.store : appData (false).getChildFile ("carpeta-de-datos.txt");
        }

        /** Con el cerrojo echado. */
        inline void load (State& s)
        {
            if (s.loaded)
                return;
            s.loaded = true;
            s.chosen = juce::File();
            s.previous.clear();
            const auto file = storeFile (s);
            if (! file.existsAsFile())
                return;
            const auto lines = juce::StringArray::fromLines (file.loadFileAsString());       // quita la marca UTF-8 del instalador
            s.chosen = fileFromPath (lines[0]);
            for (int i = 1; i < lines.size(); ++i)
                if (const auto f = fileFromPath (lines[i]); f != juce::File() && f != s.chosen)
                    s.previous.addIfNotAlreadyThere (f);
        }
    }

    /** Documentos/AudioMasterTool. */
    inline juce::File defaultRoot()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool");
    }

    /** La carpeta de los archivos del usuario: la elegida o la de siempre. */
    inline juce::File root()
    {
        auto& s = detail::state();
        const std::lock_guard guard (s.lock);
        detail::load (s);
        return s.chosen != juce::File() ? s.chosen : defaultRoot();
    }

    /** true si el usuario ha elegido otra. */
    inline bool isCustom() { return root() != defaultRoot(); }

    /** La de ahora y, detrás, todas en las que puede haber cosas de antes. */
    inline juce::Array<juce::File> allRoots()
    {
        juce::Array<juce::File> all { root() };
        {
            auto& s = detail::state();
            const std::lock_guard guard (s.lock);
            for (const auto& f : s.previous)
                all.addIfNotAlreadyThere (f);
        }
        all.addIfNotAlreadyThere (defaultRoot());
        return all;
    }

    /** Dónde va ahora una parte pesada del programa ("Modelos/x"). 'local': de serie, en la carpeta que no viaja con el perfil. */
    inline juce::File newProgramFolder (const juce::String& name, bool local = false)
    {
        return isCustom() ? root().getChildFile ("Programa").getChildFile (name) : detail::appData (local).getChildFile (name);
    }

    /** Lo mismo pero, si ya se instaló en otra de las carpetas, esa: así no se descarga dos veces. */
    inline juce::File programFolder (const juce::String& name, bool local = false)
    {
        const auto wanted = newProgramFolder (name, local);
        const auto used = [] (const juce::File& f) { return f.isDirectory() && f.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0; };
        if (used (wanted))
            return wanted;
        for (const auto& r : allRoots())
            if (const auto f = r.getChildFile ("Programa").getChildFile (name); used (f))
                return f;
        if (const auto f = detail::appData (local).getChildFile (name); used (f))
            return f;
        return wanted;
    }

    /**
        La carpeta que se usará de verdad si el usuario señala 'picked': esa misma si está vacía o ya es una de datos,
        y si no una «AudioMasterTool» dentro, para no mezclar. Nunca dentro de la del programa, que se borra entera al
        desinstalar: en ese caso, al lado.
    */
    inline juce::File folderFor (const juce::File& picked, const juce::File& programFolder)
    {
        const auto inProgram = [&programFolder] (const juce::File& f)
        {
            return programFolder != juce::File() && (f == programFolder || f.isAChildOf (programFolder));
        };
        if (inProgram (picked))
            return programFolder.getParentDirectory().getChildFile ("AudioMasterTool Datos");
        const bool isRoot = picked.getParentDirectory() == picked;
        const bool ours = picked.getChildFile ("Biblioteca").isDirectory() || picked.getChildFile ("Proyectos").isDirectory();
        if (ours || (! isRoot && picked.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0))
            return picked;
        const auto inside = picked.getChildFile ("AudioMasterTool");
        return inProgram (inside) ? picked.getChildFile ("AudioMasterTool Datos") : inside;
    }

    /**
        Cambia la carpeta (juce::File(): vuelve a la de siempre). La crea, comprueba que se puede escribir y copia los
        presets, plantillas, ritmos y atajos, que se eligen de listas. Lo demás no se mueve.
        @returns vacío o la ruta con la que no se ha podido.
    */
    inline juce::String setRoot (const juce::File& newRoot)
    {
        const auto before = root();
        const auto target = newRoot != juce::File() ? newRoot : defaultRoot();
        if (target == before)
            return {};
        if (! target.createDirectory())
            return target.getFullPathName();
        const auto probe = target.getNonexistentChildFile ("amt-prueba", ".tmp", false);
        const bool writable = probe.replaceWithText ("x");
        probe.deleteFile();
        if (! writable)
            return target.getFullPathName();

        auto& s = detail::state();
        {
            const std::lock_guard guard (s.lock);
            auto previous = s.previous;
            previous.removeAllInstancesOf (target);
            if (before != defaultRoot())
                previous.addIfNotAlreadyThere (before);
            const auto chosen = target == defaultRoot() ? juce::File() : target;
            juce::StringArray lines { chosen == juce::File() ? juce::String() : chosen.getFullPathName() };
            for (const auto& f : previous)
                lines.add (f.getFullPathName());
            const auto file = detail::storeFile (s);
            if (! file.getParentDirectory().createDirectory() || ! file.replaceWithText (lines.joinIntoString ("\n")))
                return file.getFullPathName();
            s.chosen = chosen;
            s.previous = previous;
        }

        for (const auto* name : { "Presets", "Presets de pista", "Presets de m\xc3\xa1ster", "Master presets", "Plantillas", "Ritmos", "Atajos" })
        {
            const auto from = before.getChildFile (juce::String::fromUTF8 (name));
            if (! from.isDirectory())
                continue;
            for (const auto& entry : juce::RangedDirectoryIterator (from, true, "*", juce::File::findFiles))
            {
                const auto to = target.getChildFile (from.getFileName()).getChildFile (entry.getFile().getRelativePathFrom (from));
                if (! to.exists() && to.getParentDirectory().createDirectory())
                    entry.getFile().copyFileTo (to);
            }
        }
        return {};
    }

    /** Pruebas: guarda la elección en otro archivo (juce::File(): el de siempre) y la vuelve a leer. */
    inline void useStoreFile (const juce::File& file)
    {
        auto& s = detail::state();
        const std::lock_guard guard (s.lock);
        s.store = file;
        s.loaded = false;
    }
}
