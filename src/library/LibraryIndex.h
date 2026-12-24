#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace amt::library
{
    /** Tipo de elemento de la biblioteca. */
    enum class EntryKind
    {
        pluginInstrument,   // VST3 instrumento
        pluginEffect,       // VST3 efecto
        sfz,                // biblioteca de muestras SFZ
        sf2                 // SoundFont 2
    };

    struct LibraryEntry
    {
        EntryKind   kind = EntryKind::sfz;
        std::string name;        // nombre para mostrar (UTF-8)
        std::string location;    // ruta del archivo o identificador del plugin
        std::string vendor;      // fabricante (plugins) o carpeta (muestras)
        std::string category;    // categoría del plugin, si la hay
        bool        favourite = false;
    };

    /** Nombre corto del tipo para la interfaz. */
    const char* kindLabel (EntryKind kind) noexcept;

    /** true si el tipo se puede tocar como instrumento. */
    bool isPlayable (EntryKind kind) noexcept;

    /** Tipo de biblioteca de muestras según la extensión (".sfz", ".sf2"), sin distinguir mayúsculas. */
    std::optional<EntryKind> sampleKindForExtension (std::string_view extensionWithDot);

    /** Nombre legible a partir del nombre de archivo: sin extensión y con '_' cambiados por espacios. */
    std::string displayNameFromFileName (std::string_view fileName);

    /**
        Pasa a minúsculas y quita tildes y diéresis de las vocales en español,
        para buscar sin preocuparse de mayúsculas ni acentos ("Piano" = "piáno").
    */
    std::string normaliseForSearch (std::string_view utf8Text);

    /**
        El identificador de un plugin sin la parte que depende de su carpeta: "VST3-Dexed-1a2b3c-44657864" da
        "VST3-Dexed-44657864". Vacío si no tiene esa forma.
    */
    std::string pluginIdentity (std::string_view identifier);

    /** Filtro de búsqueda. */
    struct Filter
    {
        std::string text;                     // palabras a buscar (todas deben aparecer)
        std::optional<EntryKind> kind;        // solo este tipo
        bool onlyPlayable = false;
        bool onlyFavourites = false;
    };

    /**
        Catálogo en memoria. Las entradas se mantienen ordenadas por nombre
        (favoritos primero) y sin duplicados (mismo tipo y ubicación).
    */
    class LibraryIndex
    {
    public:
        /** Sustituye todas las entradas de los tipos indicados (p. ej. tras volver a escanear). */
        void replaceKinds (const std::vector<EntryKind>& kinds, std::vector<LibraryEntry> newEntries);

        void add (LibraryEntry entry);
        bool remove (EntryKind kind, const std::string& location);
        bool setFavourite (EntryKind kind, const std::string& location, bool favourite);

        const std::vector<LibraryEntry>& entries() const noexcept { return items; }
        const LibraryEntry* find (EntryKind kind, const std::string& location) const;
        /** Como find, pero un plugin vale aunque esté instalado en otra carpeta (proyecto hecho en otro ordenador). */
        const LibraryEntry* findAnywhere (EntryKind kind, const std::string& location) const;

        /** Índices (en entries()) que cumplen el filtro, en orden. */
        std::vector<std::size_t> search (const Filter& filter) const;

        std::size_t count (EntryKind kind) const;

    private:
        void sortAndDeduplicate();

        std::vector<LibraryEntry> items;
    };
}
