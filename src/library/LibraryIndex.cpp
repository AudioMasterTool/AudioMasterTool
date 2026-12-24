#include "library/LibraryIndex.h"

#include <algorithm>
#include <cctype>

namespace amt::library
{
    const char* kindLabel (EntryKind kind) noexcept
    {
        switch (kind)
        {
            case EntryKind::pluginInstrument: return "VST3 instrumento";
            case EntryKind::pluginEffect:     return "VST3 efecto";
            case EntryKind::sfz:              return "SFZ";
            case EntryKind::sf2:              return "SoundFont";
        }
        return "";
    }

    bool isPlayable (EntryKind kind) noexcept
    {
        return kind != EntryKind::pluginEffect;
    }

    std::optional<EntryKind> sampleKindForExtension (std::string_view ext)
    {
        std::string lower (ext);
        std::transform (lower.begin(), lower.end(), lower.begin(),
                        [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });

        if (lower == ".sfz") return EntryKind::sfz;
        if (lower == ".sf2") return EntryKind::sf2;
        return std::nullopt;
    }

    std::string displayNameFromFileName (std::string_view fileName)
    {
        std::string name (fileName);

        if (const auto dot = name.find_last_of ('.'); dot != std::string::npos && dot > 0)
            name.erase (dot);

        std::replace (name.begin(), name.end(), '_', ' ');

        // Espacios repetidos o en los extremos
        std::string out;
        for (const char c : name)
            if (! (c == ' ' && (out.empty() || out.back() == ' ')))
                out += c;
        while (! out.empty() && out.back() == ' ')
            out.pop_back();

        return out.empty() ? std::string (fileName) : out;
    }

    std::string normaliseForSearch (std::string_view text)
    {
        std::string out;
        out.reserve (text.size());

        for (std::size_t i = 0; i < text.size(); ++i)
        {
            const auto c = static_cast<unsigned char> (text[i]);

            // Vocales acentuadas, ü y ñ/Ñ en UTF-8 (dos bytes, primer byte 0xC3)
            if (c == 0xC3 && i + 1 < text.size())
            {
                const auto d = static_cast<unsigned char> (text[i + 1]);
                char replacement = 0;
                switch (d)
                {
                    case 0xA1: case 0x81: case 0xA0: case 0x80: replacement = 'a'; break;   // á Á à À
                    case 0xA9: case 0x89: case 0xA8: case 0x88: replacement = 'e'; break;   // é É è È
                    case 0xAD: case 0x8D: case 0xAC: case 0x8C: replacement = 'i'; break;   // í Í ì Ì
                    case 0xB3: case 0x93: case 0xB2: case 0x92: replacement = 'o'; break;   // ó Ó ò Ò
                    case 0xBA: case 0x9A: case 0xB9: case 0x99:
                    case 0xBC: case 0x9C:                       replacement = 'u'; break;   // ú Ú ù Ù ü Ü
                    case 0xB1: case 0x91:                       replacement = 'n'; break;   // ñ Ñ
                    default: break;
                }

                if (replacement != 0)
                {
                    out += replacement;
                    ++i;
                    continue;
                }
            }

            out += c < 0x80 ? static_cast<char> (std::tolower (c)) : static_cast<char> (c);
        }

        return out;
    }

    // =========================================================================
    void LibraryIndex::sortAndDeduplicate()
    {
        std::stable_sort (items.begin(), items.end(), [] (const LibraryEntry& a, const LibraryEntry& b)
        {
            if (a.favourite != b.favourite)
                return a.favourite;
            const auto na = normaliseForSearch (a.name);
            const auto nb = normaliseForSearch (b.name);
            if (na != nb)
                return na < nb;
            return a.location < b.location;
        });

        std::vector<LibraryEntry> unique;
        unique.reserve (items.size());
        for (auto& e : items)
        {
            const bool duplicate = std::any_of (unique.begin(), unique.end(), [&e] (const LibraryEntry& u)
            {
                return u.kind == e.kind && u.location == e.location;
            });
            if (! duplicate)
                unique.push_back (std::move (e));
        }
        items = std::move (unique);
    }

    void LibraryIndex::replaceKinds (const std::vector<EntryKind>& kinds, std::vector<LibraryEntry> newEntries)
    {
        // Se conservan los favoritos de las entradas que siguen existiendo.
        for (auto& n : newEntries)
            if (const auto* old = find (n.kind, n.location))
                n.favourite = n.favourite || old->favourite;

        items.erase (std::remove_if (items.begin(), items.end(), [&kinds] (const LibraryEntry& e)
                     {
                         return std::find (kinds.begin(), kinds.end(), e.kind) != kinds.end();
                     }),
                     items.end());

        for (auto& n : newEntries)
            items.push_back (std::move (n));

        sortAndDeduplicate();
    }

    void LibraryIndex::add (LibraryEntry entry)
    {
        items.push_back (std::move (entry));
        sortAndDeduplicate();
    }

    bool LibraryIndex::remove (EntryKind kind, const std::string& location)
    {
        const auto before = items.size();
        items.erase (std::remove_if (items.begin(), items.end(), [&] (const LibraryEntry& e)
                     {
                         return e.kind == kind && e.location == location;
                     }),
                     items.end());
        return items.size() != before;
    }

    bool LibraryIndex::setFavourite (EntryKind kind, const std::string& location, bool favourite)
    {
        for (auto& e : items)
        {
            if (e.kind == kind && e.location == location)
            {
                e.favourite = favourite;
                sortAndDeduplicate();
                return true;
            }
        }
        return false;
    }

    std::string pluginIdentity (std::string_view identifier)
    {
        const auto isHex = [] (std::string_view text)
        {
            return ! text.empty() && std::all_of (text.begin(), text.end(), [] (char ch)
                   { return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F'); });
        };
        const auto last = identifier.rfind ('-');
        if (last == std::string_view::npos || last == 0)
            return {};
        const auto previous = identifier.rfind ('-', last - 1);
        if (previous == std::string_view::npos || previous == 0
            || ! isHex (identifier.substr (last + 1)) || ! isHex (identifier.substr (previous + 1, last - previous - 1)))
            return {};
        return std::string (identifier.substr (0, previous)) + std::string (identifier.substr (last));
    }

    const LibraryEntry* LibraryIndex::findAnywhere (EntryKind kind, const std::string& location) const
    {
        if (const auto* exact = find (kind, location))
            return exact;
        if (kind != EntryKind::pluginInstrument && kind != EntryKind::pluginEffect)
            return nullptr;
        const auto identity = pluginIdentity (location);
        if (identity.empty())
            return nullptr;
        for (const auto& e : items)
            if (e.kind == kind && pluginIdentity (e.location) == identity)
                return &e;
        return nullptr;
    }

    const LibraryEntry* LibraryIndex::find (EntryKind kind, const std::string& location) const
    {
        for (const auto& e : items)
            if (e.kind == kind && e.location == location)
                return &e;
        return nullptr;
    }

    std::vector<std::size_t> LibraryIndex::search (const Filter& filter) const
    {
        // Palabras del texto de búsqueda
        std::vector<std::string> words;
        {
            const auto text = normaliseForSearch (filter.text);
            std::string current;
            for (const char c : text)
            {
                if (c == ' ' || c == '\t')
                {
                    if (! current.empty())
                        words.push_back (current);
                    current.clear();
                }
                else
                {
                    current += c;
                }
            }
            if (! current.empty())
                words.push_back (current);
        }

        std::vector<std::size_t> result;
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            const auto& e = items[i];

            if (filter.kind.has_value() && e.kind != *filter.kind)
                continue;
            if (filter.onlyPlayable && ! isPlayable (e.kind))
                continue;
            if (filter.onlyFavourites && ! e.favourite)
                continue;

            const auto haystack = normaliseForSearch (e.name + " " + e.vendor + " " + e.category + " " + kindLabel (e.kind));
            const bool matches = std::all_of (words.begin(), words.end(), [&haystack] (const std::string& w)
            {
                return haystack.find (w) != std::string::npos;
            });

            if (matches)
                result.push_back (i);
        }
        return result;
    }

    std::size_t LibraryIndex::count (EntryKind kind) const
    {
        return static_cast<std::size_t> (std::count_if (items.begin(), items.end(),
                                                        [kind] (const LibraryEntry& e) { return e.kind == kind; }));
    }
}
