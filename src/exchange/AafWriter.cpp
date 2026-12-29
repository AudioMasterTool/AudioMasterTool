#include "exchange/Aaf.h"
#include "exchange/CompoundFile.h"

#include "AmtExchangeData.h"
#include "i18n/I18n.h"
#include "studio/AudioClip.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

#ifndef JUCE_APPLICATION_VERSION_STRING
 #define JUCE_APPLICATION_VERSION_STRING "0"
#endif

namespace amt::exchange
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        /** Clases de AAF: todas comparten el identificador menos un byte. */
        ClassId classOf (int code) { return { 0x01, 0x01, 0x01, 0x0d, 0x01, 0x01, 0x00, static_cast<juce::uint8> (code), 0x06, 0x0e, 0x2b, 0x34, 0x02, 0x06, 0x01, 0x01 }; }
        constexpr ClassId soundData { 0x02, 0x02, 0x03, 0x01, 0x00, 0x02, 0x00, 0x00, 0x06, 0x0e, 0x2b, 0x34, 0x04, 0x01, 0x01, 0x01 };
        constexpr ClassId timecodeData { 0x01, 0x02, 0x03, 0x01, 0x00, 0x01, 0x00, 0x00, 0x06, 0x0e, 0x2b, 0x34, 0x04, 0x01, 0x01, 0x01 };
        constexpr ClassId topLevel { 0x02, 0x01, 0x01, 0x0d, 0x01, 0x01, 0x00, 0x07, 0x06, 0x0e, 0x2b, 0x34, 0x04, 0x01, 0x01, 0x01 };
        constexpr ClassId gainOperation { 0x94, 0xa8, 0x2e, 0x9d, 0x68, 0x09, 0xd3, 0x11, 0x8a, 0x38, 0x00, 0x50, 0x04, 0x0e, 0xf7, 0xd2 };
        constexpr ClassId panOperation { 0x93, 0xa8, 0x2e, 0x9d, 0x68, 0x09, 0xd3, 0x11, 0x8a, 0x38, 0x00, 0x50, 0x04, 0x0e, 0xf7, 0xd2 };
        constexpr ClassId dissolveOperation { 0x41, 0xea, 0x3b, 0x0c, 0x05, 0xfc, 0xd2, 0x11, 0x8a, 0x29, 0x00, 0x50, 0x04, 0x0e, 0xf7, 0xd2 };
        constexpr ClassId amplitudeParameter { 0x21, 0x23, 0x96, 0xe4, 0x67, 0x22, 0xd3, 0x11, 0x8a, 0x4c, 0x00, 0x50, 0x04, 0x0e, 0xf7, 0xd2 };
        constexpr ClassId panParameter { 0x22, 0x23, 0x96, 0xe4, 0x67, 0x22, 0xd3, 0x11, 0x8a, 0x4c, 0x00, 0x50, 0x04, 0x0e, 0xf7, 0xd2 };
        constexpr ClassId linearInterpolation { 0xa4, 0x85, 0x6c, 0x5b, 0xde, 0x0e, 0xd3, 0x11, 0x80, 0xa9, 0x00, 0x60, 0x08, 0x14, 0x3e, 0x6f };
        constexpr ClassId aafFile { 0x41, 0x41, 0x46, 0x42, 0x0d, 0x00, 0x4f, 0x4d, 0x06, 0x0e, 0x2b, 0x34, 0x01, 0x01, 0x01, 0xff };

        /** Qué lista de definiciones de la plantilla usa cada referencia (el orden de su «referenced properties»). */
        enum RefTable { dataDefs = 2, operationDefs = 4, interpolationDefs = 5 };

        using MobId = std::array<juce::uint8, 32>;
        MobId newMobId()
        {
            MobId id { 0x06, 0x0a, 0x2b, 0x34, 0x01, 0x01, 0x01, 0x05, 0x01, 0x01, 0x0f, 0x20, 0x13, 0x00, 0x00, 0x00 };
            const juce::Uuid uuid;
            std::copy (uuid.getRawData(), uuid.getRawData() + 16, id.begin() + 16);
            return id;
        }

        /** Un objeto de AAF: una carpeta con sus propiedades y los objetos que cuelgan de ellas. */
        class Object
        {
        public:
            Object (CompoundWriter& w, int f) : writer (w), folder (f) {}
            Object (const Object&) = delete;
            Object& operator= (const Object&) = delete;
            ~Object()
            {
                juce::MemoryOutputStream out;
                out.writeByte ('L');
                out.writeByte (0x20);
                out.writeShort (static_cast<short> (properties.size()));
                for (const auto& p : properties)
                {
                    out.writeShort (static_cast<short> (p.id));
                    out.writeShort (static_cast<short> (p.form));
                    out.writeShort (static_cast<short> (p.data.getSize()));
                }
                for (const auto& p : properties)
                    out.write (p.data.getData(), p.data.getSize());
                writer.addData (folder, "properties", out.getMemoryBlock());
            }

            template <typename Fill>
            void value (int id, Fill&& fill)
            {
                juce::MemoryOutputStream out;
                fill (out);
                properties.push_back ({ id, 0x82, out.getMemoryBlock() });
            }
            void bytes (int id, const void* data, std::size_t size) { value (id, [&] (juce::OutputStream& o) { o.write (data, size); }); }
            template <std::size_t n> void bytes (int id, const std::array<juce::uint8, n>& data) { bytes (id, data.data(), n); }
            void int16 (int id, int v) { value (id, [v] (juce::OutputStream& o) { o.writeShort (static_cast<short> (v)); }); }
            void int32 (int id, int v) { value (id, [v] (juce::OutputStream& o) { o.writeInt (v); }); }
            void int64 (int id, juce::int64 v) { value (id, [v] (juce::OutputStream& o) { o.writeInt64 (v); }); }
            void rational (int id, int a, int b) { value (id, [a, b] (juce::OutputStream& o) { o.writeInt (a); o.writeInt (b); }); }
            /** Un número real dentro de un campo que dice de qué tipo es. */
            void indirect (int id, double v)
            {
                value (id, [v] (juce::OutputStream& o)
                {
                    constexpr juce::uint8 rationalType[] { 'L', 0x00, 0x01, 0x01, 0x03, 0x00, 0x00, 0x00, 0x00, 0x06, 0x0e, 0x2b, 0x34, 0x01, 0x04, 0x01, 0x01 };
                    o.write (rationalType, sizeof (rationalType));
                    constexpr int denominator = 10'000'000;
                    o.writeInt (juce::roundToInt (juce::jlimit (0.0, 200.0, v) * denominator));
                    o.writeInt (denominator);
                });
            }
            void text (int id, const juce::String& t) { properties.push_back ({ id, 0x82, utf16 (t.substring (0, 2000)) }); }
            void now (int id)
            {
                const auto t = juce::Time::getCurrentTime().toMilliseconds();
                const juce::Time utc (t - juce::Time (t).getUTCOffsetSeconds() * 1000LL);
                value (id, [&utc] (juce::OutputStream& o)
                {
                    o.writeShort (static_cast<short> (utc.getYear()));
                    for (const int v : { utc.getMonth() + 1, utc.getDayOfMonth(), utc.getHours(), utc.getMinutes(), utc.getSeconds(), utc.getMilliseconds() / 4 })
                        o.writeByte (static_cast<char> (v));
                });
            }
            /** Referencia a una definición de la plantilla. */
            void weak (int id, RefTable table, const ClassId& key)
            {
                juce::MemoryOutputStream o;
                o.writeShort (static_cast<short> (table));
                o.writeShort (0x1b01);
                o.writeByte (0x10);
                o.write (key.data(), key.size());
                properties.push_back ({ id, 0x02, o.getMemoryBlock() });
            }

            /** Un objeto que ya está en la plantilla. */
            void reference (int id, const juce::String& name) { properties.push_back ({ id, 0x22, utf16 (name) }); }
            /** Un objeto que cuelga de esta propiedad. */
            int child (int id, const char* name, int code)
            {
                const auto full = named (name, id);
                properties.push_back ({ id, 0x22, utf16 (full) });
                return writer.addFolder (folder, full, classOf (code));
            }
            /** Una lista ordenada de objetos: las clases, en orden; devuelve sus carpetas. */
            std::vector<int> children (int id, const char* name, const std::vector<int>& codes)
            {
                const auto full = named (name, id);
                properties.push_back ({ id, 0x32, utf16 (full) });
                juce::MemoryOutputStream index;
                index.writeInt (static_cast<int> (codes.size()));
                index.writeInt (static_cast<int> (codes.size()));
                index.writeInt (-1);
                std::vector<int> folders;
                for (std::size_t i = 0; i < codes.size(); ++i)
                {
                    index.writeInt (static_cast<int> (i));
                    folders.push_back (writer.addFolder (folder, full + "{" + juce::String::toHexString (static_cast<int> (i)) + "}", classOf (codes[i])));
                }
                writer.addData (folder, full + " index", index.getMemoryBlock());
                return folders;
            }
            /** Un conjunto de objetos con clave. */
            template <std::size_t n>
            std::vector<int> set (int id, const char* name, int keyProperty, const std::vector<std::pair<int, std::array<juce::uint8, n>>>& members)
            {
                const auto full = named (name, id);
                properties.push_back ({ id, 0x3a, utf16 (full) });
                juce::MemoryOutputStream index;
                index.writeInt (static_cast<int> (members.size()));
                index.writeInt (static_cast<int> (members.size()));
                index.writeInt (-1);
                index.writeShort (static_cast<short> (keyProperty));
                index.writeByte (static_cast<char> (n));
                // En el índice van ordenados por su clave
                std::vector<std::size_t> order (members.size());
                for (std::size_t i = 0; i < order.size(); ++i)
                    order[i] = i;
                std::sort (order.begin(), order.end(), [&members] (std::size_t a, std::size_t b) { return members[a].second < members[b].second; });
                std::vector<int> folders;
                for (std::size_t i = 0; i < members.size(); ++i)
                    folders.push_back (writer.addFolder (folder, full + "{" + juce::String::toHexString (static_cast<int> (i)) + "}", classOf (members[i].first)));
                for (const auto i : order)
                {
                    index.writeInt (static_cast<int> (i));
                    index.writeInt (1);
                    index.write (members[i].second.data(), n);
                }
                writer.addData (folder, full + " index", index.getMemoryBlock());
                return folders;
            }
            void stream (int id, const char* name, juce::int64 size, CompoundWriter::Fill fill)
            {
                const auto full = named (name, id);
                auto data = utf16 (full);
                juce::MemoryBlock marked;
                marked.append ("U", 1);                 // orden de bytes sin especificar: son datos en bruto
                marked.append (data.getData(), data.getSize());
                properties.push_back ({ id, 0x42, marked });
                writer.addData (folder, full, size, std::move (fill));
            }

        private:
            static juce::String named (const char* name, int id) { return juce::String (name) + "-" + juce::String::toHexString (id); }
            static juce::MemoryBlock utf16 (const juce::String& t)
            {
                juce::MemoryBlock b;
                b.append (t.toUTF16().getAddress(), juce::CharPointer_UTF16::getBytesRequiredFor (t.getCharPointer()) + 2);
                return b;
            }
            struct Property { int id, form; juce::MemoryBlock data; };
            CompoundWriter& writer;
            const int folder;
            std::vector<Property> properties;
        };

        /** Un canal de un archivo de audio, como lo pide el AAF: PCM de 24 bits a la frecuencia de la sesión. */
        struct Essence
        {
            juce::File file;
            int channel = 0;
            juce::String name;
            juce::int64 length = 0;
            MobId master = newMobId(), source = newMobId();
        };

        class Writer
        {
        public:
            Writer (const Song& s, const KeepGoing& k, Report& r) : song (s), keepGoing (k), report (r) { formats.registerBasicFormats(); }

            juce::String write (const juce::File& file)
            {
                if (const auto error = gather(); error.isNotEmpty())
                    return error;
                const auto root = loadTemplate();
                if (root == nullptr)
                    return u ("Falta la plantilla de AAF del programa.");
                build();
                juce::TemporaryFile temp (file);
                bool written = false;
                {
                    juce::FileOutputStream out (temp.getFile());
                    written = out.openedOk() && compound->write (out, aafFile) && out.getStatus().wasOk();
                }
                if (cancelled)
                    return u ("Cancelado.");
                if (! written || ! temp.overwriteTargetFileWithTemporary())
                    return u ("No se pudo escribir ") + file.getFullPathName();
                return {};
            }

        private:
            struct Lane { const Track* track; int side; juce::String name; };       // side: 0 mono, 1 izquierda, 2 derecha

            juce::int64 at (double seconds) const { return std::llround (seconds * rate); }

            juce::String gather()
            {
                std::map<juce::String, AudioInfo> infos;
                std::map<int, int> rates;
                for (const auto& t : song.tracks)
                {
                    if (t.kind == Track::Kind::midi && ! t.clips.empty())
                        report.note (u ("AAF solo lleva audio: congela las pistas MIDI antes de exportar para que vayan. Se han quedado fuera: ") + t.name);
                    if (t.kind != Track::Kind::audio || t.clips.empty())
                        continue;
                    if (! t.devices.empty() || ! t.sends.empty() || t.output != 0)
                        report.note (u ("AAF no lleva efectos, buses ni envíos: congela la pista para que el efecto vaya en el audio."));
                    if (t.mute)
                        report.note (u ("Pistas silenciadas que irán sonando (AAF no lo dice): ") + t.name);
                    bool stereo = false;
                    for (const auto& c : t.clips)
                    {
                        auto& info = infos[c.file.getFullPathName()];
                        if (info.samples == 0)
                        {
                            info = audioInfo (c.file).value_or (AudioInfo {});
                            if (info.samples == 0)
                                return u ("No se puede leer ") + c.file.getFullPathName();
                            ++rates[juce::roundToInt (info.sampleRate)];
                        }
                        stereo = stereo || info.channels > 1;
                    }
                    if (stereo)
                    {
                        lanes.push_back ({ &t, 1, t.name + ".L" });
                        lanes.push_back ({ &t, 2, t.name + ".R" });
                    }
                    else
                        lanes.push_back ({ &t, 0, t.name });
                }
                if (lanes.empty())
                    return u ("No hay ninguna pista de audio que llevar a AAF. Las pistas MIDI hay que congelarlas antes.");
                if (! song.markers.empty())
                    report.note (u ("Los marcadores no van en el AAF."));
                if (! song.master.devices.empty() || std::abs (song.master.volume - 1.0) > 1.0e-6 || ! song.master.volumeCurve.empty())
                    report.note (u ("El volumen y los efectos del máster no van en el AAF."));
                rate = std::max_element (rates.begin(), rates.end(), [] (const auto& a, const auto& b) { return a.second != b.second ? a.second < b.second : a.first < b.first; })->first;

                // Los que están a otra frecuencia se pasan a la de la mayoría
                for (const auto& [path, info] : infos)
                {
                    juce::File use (path);
                    if (juce::roundToInt (info.sampleRate) != rate)
                    {
                        auto temp = std::make_unique<juce::TemporaryFile> (".wav");
                        if (const auto error = studio::convertToWav (formats, use, temp->getFile(), rate, true, [this] (double) { return progress (0); }); error.isNotEmpty())
                            return cancelled ? u ("Cancelado.") : error;
                        use = temp->getFile();
                        converted.push_back (std::move (temp));
                    }
                    const auto now = audioInfo (use);
                    if (! now)
                        return u ("No se puede leer ") + use.getFullPathName();
                    for (int c = 0; c < std::min (2, now->channels); ++c)
                    {
                        Essence e;
                        e.file = use;
                        e.channel = c;
                        e.name = juce::File (path).getFileNameWithoutExtension() + (now->channels > 1 ? (c == 0 ? ".L" : ".R") : "");
                        e.length = now->samples;
                        byFile[path].push_back (essences.size());
                        essences.push_back (std::move (e));
                        total += now->samples * 3;
                    }
                }
                return {};
            }

            bool progress (juce::int64 bytes)
            {
                done += bytes;
                cancelled = cancelled || (keepGoing != nullptr && ! keepGoing (total > 0 ? std::min (1.0, static_cast<double> (done) / static_cast<double> (total)) : 0.0));
                return ! cancelled;
            }

            CompoundWriter* loadTemplate()
            {
                juce::MemoryInputStream packed (AmtExchange::aafplantilla_bin_gz, static_cast<std::size_t> (AmtExchange::aafplantilla_bin_gzSize), false);
                juce::GZIPDecompressorInputStream in (&packed, false, juce::GZIPDecompressorInputStream::gzipFormat);
                juce::MemoryBlock all;
                in.readIntoMemoryBlock (all);
                juce::MemoryInputStream data (all, false);
                char magic[8];
                if (data.read (magic, 8) != 8 || std::memcmp (magic, "AMTAAF01", 8) != 0)
                    return nullptr;
                std::vector<int> folders;
                while (! data.isExhausted())
                {
                    const int parent = data.readInt(), kind = data.readByte();
                    ClassId type;
                    data.read (type.data(), 16);
                    juce::MemoryBlock name, content;
                    data.readIntoMemoryBlock (name, data.readInt());
                    if (const int size = data.readInt(); size > 0)
                        data.readIntoMemoryBlock (content, size);
                    if (parent < 0)
                    {
                        compound = std::make_unique<CompoundWriter> (type);
                        folders.push_back (0);
                        continue;
                    }
                    const int under = folders[static_cast<std::size_t> (parent)];
                    if (kind == 1)
                    {
                        folders.push_back (compound->addFolder (under, name.toString(), type));
                        if (name.toString() == "Header-2")
                            header = folders.back();
                    }
                    else
                    {
                        folders.push_back (-1);
                        compound->addData (under, name.toString(), std::move (content));
                    }
                }
                return header > 0 ? compound.get() : nullptr;
            }

            void build()
            {
                Object h (*compound, header);
                h.int16 (0x3b01, 0x4949);
                h.now (0x3b02);
                h.bytes (0x3b05, std::array<juce::uint8, 2> { 1, 2 });
                h.int32 (0x3b07, 1);
                h.bytes (0x3b09, ClassId { 0x01, 0x12, 0x01, 0x0d, 0x00, 0x01, 0x00, 0x00, 0x06, 0x0e, 0x2b, 0x34, 0x04, 0x01, 0x01, 0x05 });
                h.reference (0x3b04, "Dictionary-3b04");
                {
                    Object id (*compound, h.children (0x3b06, "Identifi-ionList", { 0x30 })[0]);
                    id.text (0x3c01, "AudioMasterTool");
                    id.text (0x3c02, "AudioMasterTool");
                    const auto parts = juce::StringArray::fromTokens (JUCE_APPLICATION_VERSION_STRING, ".", {});
                    const auto version = [&parts] (juce::OutputStream& o)
                    {
                        for (int i = 0; i < 4; ++i)
                            o.writeShort (static_cast<short> (parts[i].getIntValue()));
                        o.writeByte (1);
                    };
                    id.value (0x3c03, version);
                    id.text (0x3c04, JUCE_APPLICATION_VERSION_STRING);
                    id.bytes (0x3c05, ClassId { 0x61, 0x6d, 0x74, 0x00, 0x41, 0x41, 0x46, 0x4d, 0x8a, 0x01, 0x20, 0x26, 0x12, 0x29, 0x00, 0x01 });
                    id.now (0x3c06);
                    id.value (0x3c07, version);
                    id.text (0x3c08, juce::SystemStats::getOperatingSystemName());
                    const juce::Uuid generation;
                    id.bytes (0x3c09, generation.getRawData(), 16);
                }
                Object content (*compound, h.child (0x3b03, "Content", 0x18));
                std::vector<std::pair<int, MobId>> mobs { { 0x35, newMobId() } }, data;
                for (const auto& e : essences)
                {
                    mobs.emplace_back (0x36, e.master);
                    mobs.emplace_back (0x37, e.source);
                    data.emplace_back (0x23, e.source);
                }
                const auto mobFolders = content.set (0x1901, "Mobs", 0x4401, mobs);
                writeComposition (mobFolders[0], mobs[0].second);
                const auto dataFolders = content.set (0x1902, "EssenceData", 0x2701, data);
                for (std::size_t i = 0; i < essences.size(); ++i)
                    writeEssence (essences[i], mobFolders[1 + 2 * i], mobFolders[2 + 2 * i], dataFolders[i]);
            }

            static void mobBasics (Object& mob, const MobId& id, const juce::String& name)
            {
                mob.bytes (0x4401, id);
                mob.text (0x4402, name);
                mob.now (0x4404);
                mob.now (0x4405);
            }
            /** Una pista de un mob; devuelve la carpeta de su contenido. */
            int slot (int folder, int id, const juce::String& name, int slotRate, int physical, int contentCode)
            {
                Object s (*compound, folder);
                s.int32 (0x4801, id);
                s.text (0x4802, name);
                if (physical > 0)
                    s.int32 (0x4804, physical);
                s.rational (0x4b01, slotRate, 1);
                s.int64 (0x4b02, 0);
                return s.child (0x4803, "Segment", contentCode);
            }
            static void component (Object& o, juce::int64 length, const ClassId& kind = soundData)
            {
                o.weak (0x0201, dataDefs, kind);
                o.int64 (0x0202, length);
            }
            void sourceClip (int folder, juce::int64 length, juce::int64 start, const MobId& mob, int slotId)
            {
                Object c (*compound, folder);
                component (c, length);
                c.int64 (0x1201, start);
                c.bytes (0x1101, mob);
                c.int32 (0x1102, slotId);
            }

            void writeEssence (const Essence& e, int masterFolder, int sourceFolder, int dataFolder)
            {
                {
                    Object m (*compound, masterFolder);
                    mobBasics (m, e.master, e.name);
                    sourceClip (slot (m.children (0x4403, "Slots", { 0x3b })[0], 1, e.name, rate, 1, 0x11), e.length, 0, e.source, 1);
                }
                {
                    Object s (*compound, sourceFolder);
                    mobBasics (s, e.source, e.name);
                    sourceClip (slot (s.children (0x4403, "Slots", { 0x3b })[0], 1, e.name, rate, 1, 0x11), e.length, 0, MobId {}, 0);
                    Object d (*compound, s.child (0x4701, "EssenceDescription", 0x48));
                    d.rational (0x3001, rate, 1);
                    d.int64 (0x3002, e.length);
                    d.int32 (0x3d01, 24);
                    d.rational (0x3d03, rate, 1);
                    d.int32 (0x3d07, 1);
                    d.int32 (0x3d09, rate * 3);
                    d.int16 (0x3d0a, 3);
                }
                Object data (*compound, dataFolder);
                data.bytes (0x2701, e.source);
                data.stream (0x2702, "Data", e.length * 3, [this, &e] (char* out, juce::int64 position, int bytes) { return fill (e, out, position, bytes); });
            }

            /** Los bytes de un trozo del PCM. Se piden en orden y de cualquier tamaño. */
            bool fill (const Essence& e, char* out, juce::int64 position, int bytes)
            {
                if (open.file != e.file || open.reader == nullptr)
                {
                    open.reader.reset (formats.createReaderFor (e.file));
                    open.file = e.file;
                }
                if (open.reader == nullptr)
                    return false;
                const auto first = position / 3, last = (position + bytes + 2) / 3;
                const int count = static_cast<int> (last - first);
                juce::AudioBuffer<float> part (std::max (1, std::min (2, static_cast<int> (open.reader->numChannels))), count);
                if (! open.reader->read (&part, 0, count, first, true, true))
                    return false;
                const auto* samples = part.getReadPointer (std::min (e.channel, part.getNumChannels() - 1));
                for (int i = 0; i < bytes; ++i)
                {
                    const auto byte = position + i;
                    const auto v = juce::roundToInt (juce::jlimit (-1.0, 8388607.0 / 8388608.0, static_cast<double> (samples[byte / 3 - first])) * 8388608.0);
                    out[i] = static_cast<char> ((v >> (8 * static_cast<int> (byte % 3))) & 0xff);
                }
                return progress (bytes);
            }

            void writeComposition (int folder, const MobId& id)
            {
                Object m (*compound, folder);
                mobBasics (m, id, song.title);
                m.bytes (0x4408, topLevel);
                const auto length = std::max<juce::int64> (1, at (song.length()));
                const auto slots = m.children (0x4403, "Slots", std::vector<int> (lanes.size() + 1, 0x3b));
                {
                    Object t (*compound, slot (slots[0], 1, "TC", 25, 1, 0x14));
                    component (t, std::max<juce::int64> (1, (length * 25 + rate - 1) / rate), timecodeData);
                    t.int64 (0x1501, 0);
                    t.int16 (0x1502, 25);
                    t.value (0x1503, [] (juce::OutputStream& o) { o.writeByte (0); });
                }
                for (std::size_t i = 0; i < lanes.size(); ++i)
                {
                    const auto& lane = lanes[i];
                    const auto& t = *lane.track;
                    const bool gain = std::abs (t.volume - 1.0) > 1.0e-6 || ! t.volumeCurve.empty();
                    const double pan = lane.side == 0 ? (t.pan + 1.0) * 0.5 : lane.side == 1 ? 0.0 : 1.0;
                    auto panCurve = lane.side == 0 ? t.panCurve : Curve();
                    if (lane.side != 0 && (std::abs (t.pan) > 1.0e-6 || ! t.panCurve.empty()))
                        report.note (u ("El panorama de las pistas estéreo no va: cada canal queda a su lado."));
                    for (auto& p : panCurve)
                        p.value = (p.value + 1.0) * 0.5;
                    int content = slot (slots[i + 1], static_cast<int> (i) + 2, lane.name, rate, static_cast<int> (i) + 1, 0x0a);
                    content = operation (content, length, panOperation, panParameter, pan, panCurve, gain ? 0x0a : 0x0f);
                    if (gain)
                        content = operation (content, length, gainOperation, amplitudeParameter, t.volume, t.volumeCurve, 0x0f);
                    writeSequence (content, lane, length);
                }
            }

            /** Un efecto sobre lo que lleva dentro, con un valor fijo o una curva; devuelve la carpeta de lo de dentro. */
            int operation (int folder, juce::int64 length, const ClassId& kind, const ClassId& parameter, double fixed, const Curve& curve, int insideCode)
            {
                Object o (*compound, folder);
                component (o, length);
                o.weak (0x0b01, operationDefs, kind);
                {
                    const std::vector<std::pair<int, ClassId>> one { { curve.empty() ? 0x3d : 0x3e, parameter } };
                    Object p (*compound, o.set (0x0b03, "Parameters", 0x4c01, one)[0]);
                    p.bytes (0x4c01, parameter);
                    if (curve.empty())
                        p.indirect (0x4d01, fixed);
                    else
                    {
                        p.weak (0x4e01, interpolationDefs, linearInterpolation);
                        const auto points = linearPoints (curve, length);
                        const auto folders = p.children (0x4e02, "PointList", std::vector<int> (points.size(), 0x19));
                        for (std::size_t i = 0; i < points.size(); ++i)
                        {
                            Object x (*compound, folders[i]);
                            x.indirect (0x1a02, points[i].second);
                            x.rational (0x1a03, static_cast<int> (points[i].first), static_cast<int> (length));
                        }
                    }
                }
                return o.children (0x0b02, "InputSegments", { insideCode })[0];
            }

            /** La curva en muestras y en rectas, de punta a punta: un salto es una recta de una muestra. */
            std::vector<std::pair<juce::int64, double>> linearPoints (const Curve& curve, juce::int64 length) const
            {
                std::vector<std::pair<juce::int64, double>> points;
                const auto add = [&points, length] (juce::int64 where, double v)
                {
                    where = juce::jlimit<juce::int64> (0, length, where);
                    if (! points.empty() && points.back().first == where)
                        points.back().second = v;
                    else if (points.empty() || where > points.back().first)
                        points.emplace_back (where, v);
                };
                add (0, curveAt (curve, 0.0));
                for (std::size_t i = 0; i < curve.size(); ++i)
                {
                    if (i > 0 && curve[i - 1].hold)
                        add (at (curve[i].seconds) - 1, curve[i - 1].value);
                    add (at (curve[i].seconds), curve[i].value);
                }
                add (length, curveAt (curve, song.length()));
                return points;
            }

            void writeSequence (int folder, const Lane& lane, juce::int64 length)
            {
                // Un fundido es una transición entre un hueco y la toma: la transición pisa a los dos
                struct Part { int code; juce::int64 length; const Clip* clip; juce::int64 start; };
                std::vector<Part> parts;
                juce::int64 now = 0, owed = 0;                  // lo que el hueco siguiente tiene que alargarse por el fundido de salida
                const auto gap = [&] (juce::int64 to, juce::int64 fade)
                {
                    if (const auto n = to - now + owed + fade; n > 0)
                        parts.push_back ({ 0x09, n, nullptr, 0 });
                    owed = 0;
                };
                for (const auto& c : lane.track->clips)
                {
                    const auto start = std::max (now, at (c.start)), end = std::min (length, at (c.end()));
                    const auto size = end - start;
                    if (size <= 0)
                        continue;
                    auto in = juce::jlimit<juce::int64> (0, size, at (c.fadeIn)), out = juce::jlimit<juce::int64> (0, size, at (c.fadeOut));
                    if (in + out > size)
                        out = size - in;
                    gap (start, in);
                    if (in > 0)
                        parts.push_back ({ 0x17, in, nullptr, 0 });
                    parts.push_back ({ 0x0a, size, &c, at (c.offset) + start - at (c.start) });
                    if (out > 0)
                        parts.push_back ({ 0x17, out, nullptr, 0 });
                    owed = out;
                    now = end;
                }
                gap (length, 0);

                Object s (*compound, folder);
                component (s, length);
                std::vector<int> codes;
                for (const auto& p : parts)
                    codes.push_back (p.code);
                const auto folders = s.children (0x1001, "Components", codes);
                for (std::size_t i = 0; i < parts.size(); ++i)
                {
                    const auto& p = parts[i];
                    if (p.clip != nullptr)
                    {
                        const auto& sources = byFile[p.clip->file.getFullPathName()];
                        const auto& e = essences[sources[lane.side == 2 && sources.size() > 1 ? 1 : 0]];
                        const int clip = operation (folders[i], p.length, gainOperation, amplitudeParameter, std::pow (10.0, p.clip->gainDb / 20.0), {}, 0x11);
                        sourceClip (clip, p.length, p.start, e.master, 1);
                        continue;
                    }
                    Object o (*compound, folders[i]);
                    component (o, p.length);
                    if (p.code != 0x17)
                        continue;
                    o.int64 (0x1802, 0);
                    Object effect (*compound, o.child (0x1801, "OperationGroup", 0x0a));
                    component (effect, p.length);
                    effect.weak (0x0b01, operationDefs, dissolveOperation);
                }
            }

            const Song& song;
            const KeepGoing& keepGoing;
            Report& report;
            juce::AudioFormatManager formats;
            std::unique_ptr<CompoundWriter> compound;
            int header = -1, rate = 48000;
            std::vector<Lane> lanes;
            std::vector<Essence> essences;
            std::map<juce::String, std::vector<std::size_t>> byFile;
            std::vector<std::unique_ptr<juce::TemporaryFile>> converted;
            struct { juce::File file; std::unique_ptr<juce::AudioFormatReader> reader; } open;
            juce::int64 total = 0, done = 0;
            bool cancelled = false;
        };
    }

    juce::String writeAaf (const Song& song, const juce::File& file, const KeepGoing& keepGoing, Report& report)
    {
        return Writer (song, keepGoing, report).write (file);
    }
}
