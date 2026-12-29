#include "exchange/CompoundFile.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace amt::exchange
{
    namespace
    {
        constexpr juce::uint32 freeSector = 0xffffffffu, endOfChain = 0xfffffffeu, fatSector = 0xfffffffdu, difatSector = 0xfffffffcu;
        constexpr juce::uint32 noEntry = 0xffffffffu;
        constexpr juce::uint8 magic[] { 0xd0, 0xcf, 0x11, 0xe0, 0xa1, 0xb1, 0x1a, 0xe1 };
        constexpr int maxEntries = 2'000'000;

        juce::uint16 get16 (const juce::uint8* p) { return juce::ByteOrder::littleEndianShort (p); }
        juce::uint32 get32 (const juce::uint8* p) { return juce::ByteOrder::littleEndianInt (p); }
    }

    CompoundReader::CompoundReader (const juce::File& file) : in (file) { valid = in.openedOk() && open(); }

    bool CompoundReader::readSector (juce::uint32 sector, int offset, void* data, int bytes)
    {
        const auto at = (static_cast<juce::int64> (sector) + 1) * sectorSize + offset;
        if (at + bytes > fileSize)
        {
            // El último sector puede venir recortado: lo que falta son ceros
            std::memset (data, 0, static_cast<std::size_t> (bytes));
            const auto there = fileSize - at;
            return there > 0 && in.setPosition (at) && in.read (data, static_cast<int> (there)) == static_cast<int> (there);
        }
        return in.setPosition (at) && in.read (data, bytes) == bytes;
    }

    std::vector<juce::uint32> CompoundReader::chain (juce::uint32 start, juce::int64 maxSectors) const
    {
        std::vector<juce::uint32> list;
        for (auto s = start; s < fat.size() && static_cast<juce::int64> (list.size()) < maxSectors; s = fat[s])
            list.push_back (s);         // maxSectors también corta las cadenas que se muerden la cola
        return list;
    }

    bool CompoundReader::open()
    {
        fileSize = in.getTotalLength();
        juce::uint8 h[512];
        if (fileSize < 1024 || in.read (h, 512) != 512 || std::memcmp (h, magic, 8) != 0)
            return false;
        const int shift = get16 (h + 30), miniShift = get16 (h + 32);
        if ((shift != 9 && shift != 12) || miniShift != 6)
            return false;
        sectorSize = 1 << shift;
        miniSize = 1 << miniShift;
        miniLimit = get32 (h + 56);
        if (miniLimit > 1 << 20)
            return false;
        const auto maxSectors = fileSize / sectorSize + 1;
        const int perSector = sectorSize / 4;

        // Dónde está la tabla de sectores
        std::vector<juce::uint32> fatSectors;
        for (int i = 0; i < 109; ++i)
            if (const auto s = get32 (h + 76 + 4 * i); s < fatSector)
                fatSectors.push_back (s);
        std::vector<juce::uint8> sector (static_cast<std::size_t> (sectorSize));
        auto next = get32 (h + 68);
        for (juce::int64 n = 0; next < fatSector && next < static_cast<juce::uint64> (maxSectors) && n < maxSectors; ++n)
        {
            if (next == 0 && get32 (h + 72) == 0)
                break;
            if (next == difatSector || ! readSector (next, 0, sector.data(), sectorSize))
                return false;
            for (int i = 0; i < perSector - 1; ++i)
                if (const auto s = get32 (sector.data() + 4 * i); s < fatSector)
                    fatSectors.push_back (s);
            next = get32 (sector.data() + 4 * (perSector - 1));
        }
        if (static_cast<juce::int64> (fatSectors.size()) > maxSectors)
            return false;
        const auto load = [&] (const std::vector<juce::uint32>& list, std::vector<juce::uint32>& table)
        {
            table.reserve (list.size() * static_cast<std::size_t> (perSector));
            for (const auto s : list)
            {
                if (! readSector (s, 0, sector.data(), sectorSize))
                    return false;
                for (int i = 0; i < perSector; ++i)
                    table.push_back (get32 (sector.data() + 4 * i));
            }
            return true;
        };
        if (! load (fatSectors, fat) || ! load (chain (get32 (h + 60), maxSectors), miniFat))
            return false;

        // Las entradas
        struct Raw { juce::uint32 left, right, child; };
        std::vector<Raw> raw;
        for (const auto s : chain (get32 (h + 48), std::min<juce::int64> (maxSectors, maxEntries / (sectorSize / 128))))
        {
            if (! readSector (s, 0, sector.data(), sectorSize))
                return false;
            for (int at = 0; at < sectorSize; at += 128)
            {
                const auto* d = sector.data() + at;
                Entry e;
                const int kind = d[66], nameBytes = juce::jlimit (0, 64, static_cast<int> (get16 (d + 64)));
                for (int i = 0; i + 1 < nameBytes; i += 2)
                    if (const auto c = get16 (d + i); c != 0)
                        e.name += juce::String::charToString (c);
                e.folder = kind == 1 || kind == 5;
                std::memcpy (e.type.data(), d + 80, 16);
                e.start = get32 (d + 116);
                e.size = static_cast<juce::int64> (get32 (d + 120)) | (sectorSize == 4096 ? static_cast<juce::int64> (get32 (d + 124) & 0x7fffffffu) << 32 : 0);
                raw.push_back (kind == 0 ? Raw { noEntry, noEntry, noEntry } : Raw { get32 (d + 68), get32 (d + 72), get32 (d + 76) });
                entries.push_back (std::move (e));
            }
        }
        if (entries.empty() || ! entries[0].folder)
            return false;
        // Cada entrada cuelga de un solo sitio: así un árbol con vueltas no se recorre dos veces
        std::vector<bool> seen (entries.size(), false);
        seen[0] = true;
        std::vector<int> folders { 0 };
        while (! folders.empty())
        {
            const int folder = folders.back();
            folders.pop_back();
            std::vector<juce::uint32> pending { raw[static_cast<std::size_t> (folder)].child };
            while (! pending.empty())
            {
                const auto i = pending.back();
                pending.pop_back();
                if (i >= entries.size() || seen[i])
                    continue;
                seen[i] = true;
                entries[static_cast<std::size_t> (folder)].children.push_back (static_cast<int> (i));
                pending.push_back (raw[i].left);
                pending.push_back (raw[i].right);
                if (entries[i].folder)
                    folders.push_back (static_cast<int> (i));
            }
        }
        miniChain = chain (entries[0].start, maxSectors);
        return true;
    }

    int CompoundReader::find (int parent, const juce::String& name) const
    {
        if (parent >= 0 && parent < static_cast<int> (entries.size()))
            for (const int c : entries[static_cast<std::size_t> (parent)].children)
                if (entries[static_cast<std::size_t> (c)].name.equalsIgnoreCase (name))
                    return c;
        return -1;
    }

    bool CompoundReader::read (int index, juce::int64 from, void* data, int bytes)
    {
        if (index < 0 || index >= static_cast<int> (entries.size()) || from < 0 || bytes < 0)
            return false;
        const auto& e = entries[static_cast<std::size_t> (index)];
        if (e.folder || from + bytes > e.size)
            return false;
        const bool mini = e.size < miniLimit;
        if (cachedEntry != index)
        {
            cachedEntry = index;
            cachedChain.clear();
            const auto limit = mini ? e.size / miniSize + 1 : std::min (e.size / sectorSize + 1, fileSize / sectorSize + 1);
            if (mini)
                for (auto s = e.start; s < miniFat.size() && static_cast<juce::int64> (cachedChain.size()) < limit; s = miniFat[s])
                    cachedChain.push_back (s);
            else
                cachedChain = chain (e.start, limit);
        }
        auto* out = static_cast<char*> (data);
        const int unit = mini ? miniSize : sectorSize;
        while (bytes > 0)
        {
            const auto part = static_cast<std::size_t> (from / unit);
            const int inside = static_cast<int> (from % unit), count = std::min (bytes, unit - inside);
            if (part >= cachedChain.size())
                return false;
            if (mini)
            {
                const auto at = static_cast<juce::int64> (cachedChain[part]) * miniSize + inside;
                const auto host = static_cast<std::size_t> (at / sectorSize);
                if (host >= miniChain.size() || ! readSector (miniChain[host], static_cast<int> (at % sectorSize), out, count))
                    return false;
            }
            else if (! readSector (cachedChain[part], inside, out, count))
                return false;
            out += count;
            from += count;
            bytes -= count;
        }
        return true;
    }

    juce::MemoryBlock CompoundReader::read (int index, juce::int64 limit)
    {
        juce::MemoryBlock data;
        if (index < 0 || index >= static_cast<int> (entries.size()))
            return data;
        const auto size = entries[static_cast<std::size_t> (index)].size;
        if (size <= 0 || size > std::min (limit, fileSize) || size > 0x7fffffff)
            return data;
        data.setSize (static_cast<std::size_t> (size));
        if (! read (index, 0, data.getData(), static_cast<int> (size)))
            data.reset();
        return data;
    }

    // =====================================================================================
    CompoundWriter::CompoundWriter (const ClassId& rootType) { items.push_back ({ "Root Entry", true, rootType, 0, {}, {}, {} }); }

    int CompoundWriter::addFolder (int parent, const juce::String& name, const ClassId& type)
    {
        const int index = static_cast<int> (items.size());
        items.push_back ({ name, true, type, 0, {}, {}, {} });
        items[static_cast<std::size_t> (parent)].children.push_back (index);
        return index;
    }

    void CompoundWriter::addData (int parent, const juce::String& name, juce::MemoryBlock data)
    {
        const auto size = static_cast<juce::int64> (data.getSize());
        items[static_cast<std::size_t> (parent)].children.push_back (static_cast<int> (items.size()));
        items.push_back ({ name, false, {}, size, std::move (data), {}, {} });
    }

    void CompoundWriter::addData (int parent, const juce::String& name, juce::int64 size, Fill fill)
    {
        if (size < 4096)            // las pequeñas van juntas en un solo sitio: se piden ya
        {
            juce::MemoryBlock data (static_cast<std::size_t> (size), true);
            if (size > 0)
                fill (static_cast<char*> (data.getData()), 0, static_cast<int> (size));
            addData (parent, name, std::move (data));
            return;
        }
        items[static_cast<std::size_t> (parent)].children.push_back (static_cast<int> (items.size()));
        items.push_back ({ name, false, {}, size, {}, std::move (fill), {} });
    }

    bool CompoundWriter::write (juce::OutputStream& out, const ClassId& fileType)
    {
        constexpr int sectorSize = 4096, miniSize = 64, perSector = sectorSize / 4;
        constexpr juce::int64 miniLimit = 4096;
        const auto count = items.size();

        // --- Orden de las entradas de cada carpeta: por largo del nombre y luego por mayúsculas (lo manda el formato) ---
        struct Node { juce::uint32 left = noEntry, right = noEntry, child = noEntry; bool black = true; };
        std::vector<Node> nodes (count);
        const auto before = [this] (int a, int b)
        {
            const auto &x = items[static_cast<std::size_t> (a)].name, &y = items[static_cast<std::size_t> (b)].name;
            return x.length() != y.length() ? x.length() < y.length() : x.toUpperCase().compare (y.toUpperCase()) < 0;
        };
        for (std::size_t i = 0; i < count; ++i)
        {
            auto sorted = items[i].children;
            std::sort (sorted.begin(), sorted.end(), before);
            int depth = 0;                                      // el árbol equilibrado: rojo solo el último nivel, si no está lleno
            while ((std::size_t (1) << depth) - 1 < sorted.size())
                ++depth;
            const bool full = (std::size_t (1) << depth) - 1 == sorted.size();
            const std::function<juce::uint32 (int, int, int)> build = [&] (int from, int to, int level) -> juce::uint32
            {
                if (from >= to)
                    return noEntry;
                const int middle = (from + to) / 2;
                const auto index = static_cast<std::size_t> (sorted[static_cast<std::size_t> (middle)]);
                nodes[index].left = build (from, middle, level + 1);
                nodes[index].right = build (middle + 1, to, level + 1);
                nodes[index].black = full || level + 1 < depth;
                return static_cast<juce::uint32> (index);
            };
            nodes[i].child = build (0, static_cast<int> (sorted.size()), 0);
        }

        // --- Dónde va cada cosa: [datos grandes] [datos pequeños juntos] [tabla pequeña] [entradas] [tablas] ---
        std::vector<juce::uint32> fat, miniFat, start (count, endOfChain);
        const auto allocate = [&fat] (juce::int64 sectors)
        {
            const auto first = static_cast<juce::uint32> (fat.size());
            for (juce::int64 s = 0; s < sectors; ++s)
                fat.push_back (s + 1 < sectors ? static_cast<juce::uint32> (fat.size()) + 1 : endOfChain);
            return sectors > 0 ? first : endOfChain;
        };
        const auto sectorsFor = [] (juce::int64 bytes) { return (bytes + sectorSize - 1) / sectorSize; };
        for (std::size_t i = 1; i < count; ++i)
            if (! items[i].folder && items[i].size >= miniLimit)
                start[i] = allocate (sectorsFor (items[i].size));
        juce::int64 miniBytes = 0;
        for (std::size_t i = 1; i < count; ++i)
            if (! items[i].folder && items[i].size > 0 && items[i].size < miniLimit)
            {
                const auto parts = (items[i].size + miniSize - 1) / miniSize;
                start[i] = static_cast<juce::uint32> (miniFat.size());
                for (juce::int64 s = 0; s < parts; ++s)
                    miniFat.push_back (s + 1 < parts ? static_cast<juce::uint32> (miniFat.size()) + 1 : endOfChain);
                miniBytes += parts * miniSize;
            }
        start[0] = allocate (sectorsFor (miniBytes));
        const auto miniFatSectors = sectorsFor (static_cast<juce::int64> (miniFat.size()) * 4);
        const auto miniFatStart = allocate (miniFatSectors);
        const auto directorySectors = sectorsFor (static_cast<juce::int64> (count) * 128);
        const auto directoryStart = allocate (directorySectors);
        // Las tablas se cuentan a sí mismas
        juce::int64 fatSectors = 0, difatSectors = 0;
        for (;;)
        {
            const auto total = static_cast<juce::int64> (fat.size()) + fatSectors + difatSectors;
            const auto needed = (total + perSector - 1) / perSector;
            const auto extra = needed > 109 ? (needed - 109 + perSector - 2) / (perSector - 1) : 0;
            if (needed == fatSectors && extra == difatSectors)
                break;
            fatSectors = needed;
            difatSectors = extra;
        }
        const auto fatStart = static_cast<juce::uint32> (fat.size());
        for (juce::int64 i = 0; i < fatSectors; ++i)   fat.push_back (fatSector);
        const auto difatStart = static_cast<juce::uint32> (fat.size());
        for (juce::int64 i = 0; i < difatSectors; ++i) fat.push_back (difatSector);
        if (fat.size() >= 0xfffffff0u)
            return false;
        fat.resize (static_cast<std::size_t> (fatSectors * perSector), freeSector);
        miniFat.resize (static_cast<std::size_t> (miniFatSectors * perSector), freeSector);

        // --- Y se escribe en ese orden ---
        const auto pad = [&out] (juce::int64 written, int unit) { return written % unit == 0 || out.writeRepeatedByte (0, static_cast<std::size_t> (unit - written % unit)); };
        out.write (magic, 8);
        out.write (fileType.data(), 16);
        for (const int v : { 0x3e, 4, 0xfffe, 12, 6, 0, 0, 0 })
            out.writeShort (static_cast<short> (v));
        out.writeInt (static_cast<int> (directorySectors));
        out.writeInt (static_cast<int> (fatSectors));
        out.writeInt (static_cast<int> (directoryStart));
        out.writeInt (0);
        out.writeInt (static_cast<int> (miniLimit));
        out.writeInt (static_cast<int> (miniFatSectors > 0 ? miniFatStart : endOfChain));
        out.writeInt (static_cast<int> (miniFatSectors));
        out.writeInt (static_cast<int> (difatSectors > 0 ? difatStart : endOfChain));
        out.writeInt (static_cast<int> (difatSectors));
        for (juce::int64 i = 0; i < 109; ++i)
            out.writeInt (static_cast<int> (i < fatSectors ? fatStart + static_cast<juce::uint32> (i) : freeSector));
        if (! pad (512, sectorSize))
            return false;

        juce::HeapBlock<char> buffer (1 << 16);
        for (std::size_t i = 1; i < count; ++i)
        {
            auto& item = items[i];
            if (item.folder || item.size < miniLimit)
                continue;
            if (item.fill == nullptr)
            {
                if (! out.write (item.data.getData(), item.data.getSize()))
                    return false;
            }
            else
                for (juce::int64 at = 0; at < item.size;)
                {
                    const int n = static_cast<int> (std::min<juce::int64> (1 << 16, item.size - at));
                    if (! item.fill (buffer, at, n) || ! out.write (buffer, static_cast<std::size_t> (n)))
                        return false;
                    at += n;
                }
            if (! pad (item.size, sectorSize))
                return false;
        }
        for (std::size_t i = 1; i < count; ++i)
            if (const auto& item = items[i]; ! item.folder && item.size > 0 && item.size < miniLimit)
                if (! out.write (item.data.getData(), item.data.getSize()) || ! pad (item.size, miniSize))
                    return false;
        if (! pad (miniBytes, sectorSize))
            return false;
        for (const auto v : miniFat)
            out.writeInt (static_cast<int> (v));
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto& item = items[i];
            juce::uint8 name[64] {};
            const int length = std::min (31, item.name.length());
            for (int c = 0; c < length; ++c)
            {
                name[2 * c] = static_cast<juce::uint8> (item.name[c] & 0xff);
                name[2 * c + 1] = static_cast<juce::uint8> ((item.name[c] >> 8) & 0xff);
            }
            out.write (name, 64);
            out.writeShort (static_cast<short> ((length + 1) * 2));
            out.writeByte (static_cast<char> (i == 0 ? 5 : item.folder ? 1 : 2));
            out.writeByte (nodes[i].black ? 1 : 0);
            out.writeInt (static_cast<int> (nodes[i].left));
            out.writeInt (static_cast<int> (nodes[i].right));
            out.writeInt (static_cast<int> (nodes[i].child));
            out.write (item.type.data(), 16);
            out.writeInt (0);
            out.writeInt64 (0);
            out.writeInt64 (0);
            out.writeInt (static_cast<int> (item.folder && i != 0 ? 0u : start[i]));
            out.writeInt64 (i == 0 ? miniBytes : item.size);
        }
        // Las entradas que sobran del último sector, vacías
        for (auto i = static_cast<juce::int64> (count); i < directorySectors * (sectorSize / 128); ++i)
        {
            out.writeRepeatedByte (0, 68);
            for (int k = 0; k < 3; ++k)
                out.writeInt (-1);
            out.writeRepeatedByte (0, 48);
        }
        for (const auto v : fat)
            out.writeInt (static_cast<int> (v));
        for (juce::int64 d = 0; d < difatSectors; ++d)
        {
            for (int i = 0; i < perSector - 1; ++i)
            {
                const auto n = 109 + d * (perSector - 1) + i;
                out.writeInt (static_cast<int> (n < fatSectors ? fatStart + static_cast<juce::uint32> (n) : freeSector));
            }
            out.writeInt (static_cast<int> (d + 1 < difatSectors ? difatStart + static_cast<juce::uint32> (d) + 1 : endOfChain));
        }
        out.flush();
        return true;
    }
}
