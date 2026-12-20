#include "ai/ToolSupport.h"
#include "i18n/I18n.h"

#include "core/Paths.h"

#include <cmath>

namespace amt::ai::support
{
    juce::String u (const char* s) { return juce::String::fromUTF8 (amt::i18n::tr (s)); }

    /** Número finito para JSON (NaN o infinito no son JSON válido). */
    juce::var num (double v, int decimals)
    {
        if (! std::isfinite (v))
            return juce::var();
        const double scale = std::pow (10.0, decimals);
        return std::round (v * scale) / scale;
    }

    juce::DynamicObject::Ptr obj() { return new juce::DynamicObject(); }

    ToolOutcome fail (const juce::String& message)
    {
        auto o = obj();
        o->setProperty ("error", message);
        return { true, juce::var (o.get()), message };
    }

    ToolOutcome ok (juce::DynamicObject::Ptr o, const juce::String& summary)
    {
        return { false, juce::var (o.get()), summary };
    }

    // --- Argumentos ---------------------------------------------------------------------
    /** Texto obligatorio (error si falta o no es texto). */
    std::optional<juce::String> text (const juce::var& args, const char* key, juce::String& error, bool required)
    {
        const auto v = args.getProperty (key, juce::var());
        if (v.isVoid() || v.isUndefined())
        {
            if (required)
                error = u ("Falta el argumento «") + key + u ("».");
            return std::nullopt;
        }
        if (! v.isString())
        {
            error = u ("«") + key + u ("» tiene que ser un texto.");
            return std::nullopt;
        }
        const auto s = v.toString();
        if (s.length() > 4096)
        {
            error = u ("«") + key + u ("» es demasiado largo.");
            return std::nullopt;
        }
        return s;
    }

    /** Número opcional dentro de un rango ('integer': sin decimales). */
    std::optional<double> number (const juce::var& args, const char* key, double lo, double hi, juce::String& error)
    {
        const auto v = args.getProperty (key, juce::var());
        if (v.isVoid() || v.isUndefined())
            return std::nullopt;
        if (! (v.isInt() || v.isInt64() || v.isDouble()))
        {
            error = u ("«") + key + u ("» tiene que ser un número.");
            return std::nullopt;
        }
        const double d = static_cast<double> (v);
        if (! std::isfinite (d) || d < lo || d > hi)
        {
            error = u ("«") + key + u ("» tiene que estar entre ") + juce::String (lo) + " y " + juce::String (hi) + ".";
            return std::nullopt;
        }
        return d;
    }

    std::optional<bool> flag (const juce::var& args, const char* key, juce::String& error)
    {
        const auto v = args.getProperty (key, juce::var());
        if (v.isVoid() || v.isUndefined())
            return std::nullopt;
        if (! v.isBool())
        {
            error = u ("«") + key + u ("» tiene que ser true o false.");
            return std::nullopt;
        }
        return static_cast<bool> (v);
    }

    /** Rechaza argumentos que la herramienta no conoce (suelen ser errores de la IA). */
    juce::String unknownArguments (const juce::var& args, std::initializer_list<const char*> known)
    {
        if (auto* o = args.getDynamicObject())
            for (const auto& p : o->getProperties())
            {
                bool found = false;
                for (const auto* k : known)
                    found = found || p.name.toString() == k;
                if (! found)
                    return u ("Argumento desconocido: «") + p.name.toString() + u ("».");
            }
        return {};
    }

    // --- Rutas --------------------------------------------------------------------------
    juce::File resolved (const juce::File& f)
    {
        if (f.exists())
            return f.getLinkedTarget();
        // Lo que aún no existe (una carpeta de proyecto nueva): se resuelve la carpeta existente más cercana
        // y se le añade el resto, para compararlo igual que las carpetas permitidas (enlaces, nombres cortos
        // de Windows como RUNNER~1...).
        const auto parent = f.getParentDirectory();
        if (parent == f)
            return f;
        return resolved (parent).getChildFile (f.getFileName());
    }

    juce::String allowedFoldersHint (const ToolContext& ctx)
    {
        if (ctx.allowedFolders.isEmpty())
            return {};
        juce::StringArray names;
        for (const auto& f : ctx.allowedFolders)
            names.add (f.getFullPathName());
        return (ctx.allowedFolders.size() == 1 ? u (" Carpeta permitida: ") : u (" Carpetas permitidas: "))
               + names.joinIntoString ("; ") + ".";
    }

    juce::String checkInput (const ToolContext& ctx, const juce::String& path, juce::File& out)
    {
        if (! isFullPath (path))
            return u ("Usa una ruta completa (por ejemplo C:\\Música\\canción.mp3): «") + path + u ("».");
        out = juce::File (path);
        if (! out.existsAsFile())
            return u ("No existe el archivo «") + out.getFullPathName() + u ("».");
        if (! ctx.allowedFolders.isEmpty() && ! isInsideFolders (out, ctx.allowedFolders))
            return u ("El archivo está fuera de las carpetas permitidas.") + allowedFoldersHint (ctx);
        return {};
    }

    /** Destino de una escritura: dentro de las carpetas permitidas, nunca el original y nunca encima de otro. */
    juce::String checkOutput (const ToolContext& ctx, const juce::String& path, const juce::File& input, juce::File& out)
    {
        if (ctx.allowedFolders.isEmpty())
            return u ("La escritura está desactivada: arranca el servidor con --allow <carpeta> para permitirla en esa carpeta.");
        if (! isFullPath (path))
            return u ("Usa una ruta completa para el archivo de salida: «") + path + u ("».");
        out = juce::File (path);
        if (! out.getParentDirectory().isDirectory())
            return u ("No existe la carpeta de destino «") + out.getParentDirectory().getFullPathName() + u ("».");
        if (! isInsideFolders (out.getParentDirectory(), ctx.allowedFolders))
            return u ("El destino está fuera de las carpetas permitidas.") + allowedFoldersHint (ctx);
        if (resolved (out) == resolved (input))
            return u ("La salida no puede ser el archivo original.");
        if (out.exists())
            out = out.getNonexistentSibling (true);
        return {};
    }

    Progress range (const Progress& p, double from, double to)
    {
        return [p, from, to] (double x) { return ! p || p (from + (to - from) * x); };
    }

    // --- Esquemas ----------------------------------------------------------------------
    juce::var prop (const char* type, const juce::String& description)
    {
        auto p = obj();
        p->setProperty ("type", type);
        p->setProperty ("description", description);
        return juce::var (p.get());
    }

    juce::var enumProp (std::initializer_list<const char*> values, const juce::String& description)
    {
        auto p = obj();
        p->setProperty ("type", "string");
        juce::Array<juce::var> e;
        for (const auto* v : values)
            e.add (juce::String (v));
        p->setProperty ("enum", e);
        p->setProperty ("description", description);
        return juce::var (p.get());
    }

    juce::var enumProp (const juce::StringArray& values, const juce::String& description)
    {
        auto p = obj();
        p->setProperty ("type", "string");
        juce::Array<juce::var> e;
        for (const auto& v : values)
            e.add (v);
        p->setProperty ("enum", e);
        p->setProperty ("description", description);
        return juce::var (p.get());
    }

    juce::var schema (std::initializer_list<std::pair<const char*, juce::var>> properties, std::initializer_list<const char*> required)
    {
        auto s = obj();
        s->setProperty ("type", "object");
        auto props = obj();
        for (const auto& [name, p] : properties)
            props->setProperty (name, p);
        s->setProperty ("properties", juce::var (props.get()));
        juce::Array<juce::var> req;
        for (const auto* r : required)
            req.add (juce::String (r));
        s->setProperty ("required", req);
        s->setProperty ("additionalProperties", false);
        return juce::var (s.get());
    }

    juce::var tool (const char* name, const juce::String& title, const juce::String& description, juce::var input,
                    bool readOnly, bool destructive)
    {
        auto t = obj();
        t->setProperty ("name", name);
        t->setProperty ("title", title);
        t->setProperty ("description", description);
        t->setProperty ("inputSchema", input);
        auto a = obj();
        a->setProperty ("title", title);
        a->setProperty ("readOnlyHint", readOnly);
        a->setProperty ("destructiveHint", destructive);
        a->setProperty ("idempotentHint", readOnly);
        a->setProperty ("openWorldHint", false);
        t->setProperty ("annotations", juce::var (a.get()));
        return juce::var (t.get());
    }
}
