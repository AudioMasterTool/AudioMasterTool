#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <functional>
#include <vector>

/**
    El contenedor de los AAF: un «archivo compuesto» de Microsoft (MS-CFB), con carpetas y datos dentro de un solo archivo.
    El lector no se fía de nada de lo que dice el archivo: todo se comprueba contra lo que de verdad ocupa.
*/
namespace amt::exchange
{
    using ClassId = std::array<juce::uint8, 16>;

    class CompoundReader
    {
    public:
        struct Entry
        {
            juce::String name;
            bool folder = false;
            ClassId type {};
            juce::int64 size = 0;
            std::vector<int> children;
            juce::uint32 start = 0;
        };

        explicit CompoundReader (const juce::File& file);
        /** false: no es un archivo compuesto o está roto. */
        bool isValid() const noexcept { return valid; }
        /** La 0 es la raíz. */
        const std::vector<Entry>& getEntries() const noexcept { return entries; }
        /** Hijo con ese nombre (−1 si no está). */
        int find (int parent, const juce::String& name) const;
        /** Los datos de una entrada; vacío si no caben en 'limit' o están rotos. */
        juce::MemoryBlock read (int entry, juce::int64 limit);
        /** Un trozo de una entrada grande. */
        bool read (int entry, juce::int64 from, void* data, int bytes);

    private:
        bool open();
        std::vector<juce::uint32> chain (juce::uint32 start, juce::int64 maxSectors) const;
        bool readSector (juce::uint32 sector, int offset, void* data, int bytes);

        juce::FileInputStream in;
        juce::int64 fileSize = 0;
        int sectorSize = 512, miniSize = 64;
        juce::int64 miniLimit = 4096;
        std::vector<juce::uint32> fat, miniFat, miniChain;
        std::vector<Entry> entries;
        int cachedEntry = -1;
        std::vector<juce::uint32> cachedChain;
        bool valid = false;
    };

    class CompoundWriter
    {
    public:
        explicit CompoundWriter (const ClassId& rootType);
        int addFolder (int parent, const juce::String& name, const ClassId& type);
        void addData (int parent, const juce::String& name, juce::MemoryBlock data);
        /** Datos que se van pidiendo al escribir, en orden: fill (destino, posición, bytes) devuelve false para dejarlo. */
        using Fill = std::function<bool (char* destination, juce::int64 position, int bytes)>;
        void addData (int parent, const juce::String& name, juce::int64 size, Fill fill);
        bool write (juce::OutputStream& out, const ClassId& fileType);

    private:
        struct Item { juce::String name; bool folder = false; ClassId type {}; juce::int64 size = 0; juce::MemoryBlock data; Fill fill; std::vector<int> children; };
        std::vector<Item> items;
    };
}
