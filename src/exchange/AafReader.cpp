#include "exchange/Aaf.h"
#include "exchange/CompoundFile.h"

#include "i18n/I18n.h"
#include "studio/AudioClip.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace amt::exchange
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        // El octavo byte de la clase de cada objeto: lo demás es igual en todas
        enum Class
        {
            essenceGroup = 0x05, commentMarker = 0x08, filler = 0x09, operationGroup = 0x0a, nestedScope = 0x0b, selector = 0x0e, sequence = 0x0f,
            sourceClip = 0x11, transition = 0x17, aifcDescriptor = 0x26, waveDescriptor = 0x2c, networkLocator = 0x32, compositionMob = 0x35,
            masterMob = 0x36, sourceMob = 0x37, eventSlot = 0x39, staticSlot = 0x3a, timelineSlot = 0x3b, constantValue = 0x3d, varyingValue = 0x3e,
            descriptiveMarker = 0x41, pcmDescriptor = 0x48
        };

        using Key = std::array<juce::uint8, 16>;
        constexpr Key soundData { 0x02, 0x02, 0x03, 0x01, 0x00, 0x02, 0x00, 0x00, 0x06, 0x0e, 0x2b, 0x34, 0x04, 0x01, 0x01, 0x01 };
        constexpr Key oldSoundData { 0xe1, 0xeb, 0xe1, 0x78, 0xef, 0x6c, 0xd2, 0x11, 0x80, 0x7d, 0x00, 0x60, 0x08, 0x14, 0x3e, 0x6f };
        constexpr Key topLevel { 0x02, 0x01, 0x01, 0x0d, 0x01, 0x01, 0x00, 0x07, 0x06, 0x0e, 0x2b, 0x34, 0x04, 0x01, 0x01, 0x01 };
        constexpr Key gainOperation { 0x94, 0xa8, 0x2e, 0x9d, 0x68, 0x09, 0xd3, 0x11, 0x8a, 0x38, 0x00, 0x50, 0x04, 0x0e, 0xf7, 0xd2 };
        constexpr Key panOperation { 0x93, 0xa8, 0x2e, 0x9d, 0x68, 0x09, 0xd3, 0x11, 0x8a, 0x38, 0x00, 0x50, 0x04, 0x0e, 0xf7, 0xd2 };
        constexpr Key combineOperation { 0x7a, 0xdd, 0x46, 0x6b, 0x2d, 0x13, 0x56, 0x48, 0xab, 0x21, 0x8b, 0x75, 0x1d, 0x84, 0x62, 0xec };
        constexpr Key constantInterpolation { 0xa5, 0x85, 0x6c, 0x5b, 0xde, 0x0e, 0xd3, 0x11, 0x80, 0xa9, 0x00, 0x60, 0x08, 0x14, 0x3e, 0x6f };

        constexpr int maxObjects = 400000, maxDepth = 24;

        class Reader
        {
        public:
            Reader (const juce::File& f, const juce::File& folder, Song& s, const KeepGoing& k, Report& r)
                : file (f), audioFolder (folder), song (s), keepGoing (k), report (r), cfb (f)
            {
                formats.registerBasicFormats();
            }

            juce::String read()
            {
                const auto bad = u ("No es un AAF, o está dañado: ") + file.getFileName();
                if (! cfb.isValid())
                    return bad;
                const int header = cfb.find (0, childName (0, 0x0002));
                const int content = header >= 0 ? child (header, 0x3b03) : -1;
                if (content < 0)
                    return bad;
                for (const int m : children (content, 0x1901))
                    if (const auto id = bytes (m, 0x4401); id.getSize() == 32)
                        mobs[idOf (id)] = m;
                for (const int e : children (content, 0x1902))
                    if (const auto id = bytes (e, 0x2701); id.getSize() == 32)
                        essences[idOf (id)] = e;
                const int top = findComposition();
                if (top < 0)
                    return u ("El AAF no tiene ningún montaje.");
                song = {};
                song.title = text (top, 0x4402);
                if (song.title.trim().isEmpty())
                    song.title = file.getFileNameWithoutExtension();
                for (const int slot : children (top, 0x4403))
                {
                    if (cancelled)
                        break;
                    if (classOf (slot) == timelineSlot)
                        readTrack (slot);
                    else if (classOf (slot) == eventSlot)
                        readMarkers (slot);
                }
                if (cancelled)
                    return u ("Cancelado.");
                if (song.tracks.empty())
                    return u ("El AAF no tiene pistas de audio.");
                song.audioFollowsTempo = false;
                report.note (u ("AAF no dice el tempo: la canción queda a 120. Si sabes el suyo, cámbialo: las tomas no se moverán."));
                return {};
            }

        private:
            // --- Objetos y propiedades ---------------------------------------------------------------------
            struct Property { int id = 0, form = 0; juce::MemoryBlock data; };

            const std::vector<Property>& properties (int object)
            {
                static const std::vector<Property> none;
                if (object < 0 || static_cast<int> (known.size()) > maxObjects)
                    return none;
                if (const auto k = known.find (object); k != known.end())
                    return k->second;
                auto& list = known[object];
                const auto raw = cfb.read (cfb.find (object, "properties"), 16 * 1024 * 1024);
                const auto* p = static_cast<const juce::uint8*> (raw.getData());
                const auto size = raw.getSize();
                if (size < 4 || p[0] != 'L')
                    return list;
                const std::size_t count = juce::ByteOrder::littleEndianShort (p + 2);
                std::size_t at = 4 + 6 * count;
                for (std::size_t i = 0; i < count && 4 + 6 * (i + 1) <= size; ++i)
                {
                    const auto* h = p + 4 + 6 * i;
                    const std::size_t length = juce::ByteOrder::littleEndianShort (h + 4);
                    if (at + length > size)
                        break;
                    list.push_back ({ juce::ByteOrder::littleEndianShort (h), juce::ByteOrder::littleEndianShort (h + 2), { p + at, length } });
                    at += length;
                }
                return list;
            }

            const Property* property (int object, int id)
            {
                for (const auto& p : properties (object))
                    if (p.id == id)
                        return &p;
                return nullptr;
            }
            juce::MemoryBlock bytes (int object, int id)
            {
                const auto* p = property (object, id);
                return p != nullptr ? p->data : juce::MemoryBlock();
            }
            static juce::String utf16 (const juce::MemoryBlock& b)
            {
                juce::String s;
                const auto* p = static_cast<const juce::uint8*> (b.getData());
                std::vector<juce::CharPointer_UTF16::CharType> units;
                for (std::size_t i = 0; i + 1 < b.getSize(); i += 2)
                {
                    const auto c = juce::ByteOrder::littleEndianShort (p + i);
                    if (c == 0)
                        break;
                    units.push_back (static_cast<juce::CharPointer_UTF16::CharType> (c));
                }
                units.push_back (0);
                return juce::CharPointer_UTF16::isValidString (units.data(), static_cast<int> (units.size() * 2)) ? juce::String (juce::CharPointer_UTF16 (units.data())) : juce::String();
            }
            juce::String text (int object, int id) { return utf16 (bytes (object, id)); }
            std::optional<juce::int64> integer (int object, int id)
            {
                const auto b = bytes (object, id);
                const auto* p = static_cast<const juce::uint8*> (b.getData());
                switch (b.getSize())
                {
                    case 1: return p[0];
                    case 2: return juce::ByteOrder::littleEndianShort (p);
                    case 4: return static_cast<juce::int32> (juce::ByteOrder::littleEndianInt (p));
                    case 8: return static_cast<juce::int64> (juce::ByteOrder::littleEndianInt64 (p));
                    default: return {};
                }
            }
            static std::optional<double> rational (const juce::uint8* p, std::size_t size)
            {
                if (size < 8)
                    return {};
                const auto a = static_cast<juce::int32> (juce::ByteOrder::littleEndianInt (p)), b = static_cast<juce::int32> (juce::ByteOrder::littleEndianInt (p + 4));
                return b != 0 ? std::optional<double> (static_cast<double> (a) / b) : std::nullopt;
            }
            std::optional<double> rational (int object, int id)
            {
                const auto b = bytes (object, id);
                return rational (static_cast<const juce::uint8*> (b.getData()), b.getSize());
            }
            /** Un campo que lleva delante su tipo: solo se entienden los racionales. */
            std::optional<double> indirect (int object, int id)
            {
                const auto b = bytes (object, id);
                return b.getSize() == 25 ? rational (static_cast<const juce::uint8*> (b.getData()) + 17, 8) : std::nullopt;
            }
            /** La definición a la que apunta: su clave es lo último. */
            Key reference (int object, int id)
            {
                Key k {};
                if (const auto b = bytes (object, id); b.getSize() >= 16)
                    std::memcpy (k.data(), static_cast<const char*> (b.getData()) + b.getSize() - 16, 16);
                return k;
            }
            Key keyOf (int object, int id) { return reference (object, id); }

            int classOf (int object) const
            {
                if (object < 0)
                    return -1;
                const auto& t = cfb.getEntries()[static_cast<std::size_t> (object)].type;
                return t[0] == 0x01 && t[1] == 0x01 && t[2] == 0x01 && t[3] == 0x0d && t[6] == 0x00 ? t[7] : -1;
            }
            juce::String childName (int object, int id) { return text (object, id); }
            int child (int object, int id) { return property (object, id) != nullptr ? cfb.find (object, childName (object, id)) : -1; }
            /** Los objetos de una lista o un conjunto, en su orden. */
            std::vector<int> children (int object, int id)
            {
                std::vector<int> list;
                const auto* p = property (object, id);
                if (p == nullptr)
                    return list;
                const auto name = childName (object, id);
                const auto index = cfb.read (cfb.find (object, name + " index"), 64 * 1024 * 1024);
                const auto* d = static_cast<const juce::uint8*> (index.getData());
                const auto size = index.getSize();
                if (size < 12)
                    return list;
                const auto count = std::min<juce::uint32> (juce::ByteOrder::littleEndianInt (d), maxObjects);
                const bool isSet = p->form == 0x3a;
                if (isSet && size < 15)
                    return list;
                const std::size_t start = isSet ? 15 : 12, step = isSet ? 8u + d[14] : 4u;
                std::map<juce::String, int> byName;
                for (const int c : cfb.getEntries()[static_cast<std::size_t> (object)].children)
                    byName[cfb.getEntries()[static_cast<std::size_t> (c)].name.toLowerCase()] = c;
                for (std::size_t i = 0; i < count && start + step * (i + 1) <= size; ++i)
                {
                    const auto local = juce::ByteOrder::littleEndianInt (d + start + step * i);
                    if (const auto found = byName.find ((name + "{" + juce::String::toHexString (static_cast<int> (local)) + "}").toLowerCase()); found != byName.end())
                        list.push_back (found->second);
                }
                return list;
            }

            using MobId = std::array<juce::uint8, 32>;
            static MobId idOf (const juce::MemoryBlock& b)
            {
                MobId id {};
                if (b.getSize() == 32)
                    std::memcpy (id.data(), b.getData(), 32);
                return id;
            }

            /** El montaje principal: el marcado como tal o, si no, el que no usa ningún otro. */
            int findComposition()
            {
                int first = -1;
                for (const auto& [id, m] : mobs)
                    if (classOf (m) == compositionMob)
                    {
                        if (keyOf (m, 0x4408) == topLevel)
                            return m;
                        if (first < 0 || children (m, 0x4403).size() > children (first, 0x4403).size())
                            first = m;
                    }
                return first;
            }

            // --- Montaje -----------------------------------------------------------------------------------
            /** De dónde sale el sonido de una toma: un canal (0: todos) de un archivo, desde un momento (segundos). */
            struct Source { juce::File file; int channel = 0; double offset = 0.0; juce::String name; };
            struct Piece
            {
                double start = 0.0, length = 0.0;               // segundos
                std::vector<Source> channels;
                double gain = 1.0, fadeIn = 0.0, fadeOut = 0.0;
                Curve curve;                                    // ganancia que cambia: segundos de la canción
            };
            struct Context
            {
                double rate = 48000.0;                          // unidades por segundo de esta pista
                double gain = 1.0;
                std::vector<int> curves;                        // efectos de ganancia variable que hay por encima
                std::vector<std::pair<double, double>> spans;   // y su sitio (empieza, dura)
                std::vector<Piece>* out = nullptr;
            };

            void readTrack (int slot)
            {
                const int segment = child (slot, 0x4803);
                if (segment < 0)
                    return;
                const auto kind = dataOf (segment, 0);
                if (kind != soundData && kind != oldSoundData)
                    return;
                Track t;
                t.id = static_cast<int> (song.tracks.size()) + 1;
                t.name = text (slot, 0x4802).trim().substring (0, 60);
                if (t.name.isEmpty())
                    t.name = u ("Pista ") + juce::String (t.id);
                std::vector<Piece> pieces;
                Context c;
                c.rate = rational (slot, 0x4b01).value_or (48000.0);
                if (! (c.rate > 0.0) || c.rate > 1.0e6)
                    return;
                c.out = &pieces;

                // El volumen y el panorama de la pista son efectos que lo envuelven todo
                int inside = segment;
                for (int depth = 0; depth < maxDepth && classOf (inside) == operationGroup; ++depth)
                {
                    const auto operation = reference (inside, 0x0b01);
                    const auto inputs = children (inside, 0x0b02);
                    if (inputs.size() != 1 || (operation != gainOperation && operation != panOperation) || ! holdsSequence (inputs[0], 0))
                        break;
                    const double length = static_cast<double> (integer (inside, 0x0202).value_or (0)) / c.rate;
                    double fixed = operation == gainOperation ? 1.0 : 0.5;
                    Curve curve;
                    readParameter (inside, 0.0, length, fixed, curve);
                    if (operation == gainOperation)
                    {
                        t.volume *= fixed;
                        if (! curve.empty())
                            t.volumeCurve = std::move (curve);
                    }
                    else
                    {
                        t.pan = juce::jlimit (-1.0, 1.0, fixed * 2.0 - 1.0);
                        for (auto& p : curve)
                            p.value = juce::jlimit (-1.0, 1.0, p.value * 2.0 - 1.0);
                        t.panCurve = std::move (curve);
                    }
                    inside = inputs[0];
                }
                evaluate (inside, 0.0, c, 0);
                place (t, pieces);
                song.tracks.push_back (std::move (t));
            }

            Key dataOf (int segment, int depth)
            {
                const auto own = reference (segment, 0x0201);
                if (own != Key {} || depth > maxDepth)
                    return own;
                for (const int id : { 0x0b02, 0x1001 })
                    if (const auto list = children (segment, id); ! list.empty())
                        return dataOf (list[0], depth + 1);
                return own;
            }

            bool holdsSequence (int segment, int depth)
            {
                if (classOf (segment) == sequence || classOf (segment) == nestedScope)
                    return true;
                if (classOf (segment) != operationGroup || depth > maxDepth)
                    return false;
                const auto inputs = children (segment, 0x0b02);
                return inputs.size() == 1 && holdsSequence (inputs[0], depth + 1);
            }

            /** El primer mando de un efecto que se entienda: un valor o una curva entre 'start' y 'start + length'. */
            void readParameter (int operation, double start, double length, double& fixed, Curve& curve)
            {
                for (const int p : children (operation, 0x0b03))
                {
                    if (classOf (p) == constantValue)
                    {
                        if (const auto v = indirect (p, 0x4d01))
                        {
                            fixed = std::max (0.0, *v);
                            return;
                        }
                    }
                    else if (classOf (p) == varyingValue)
                    {
                        const bool hold = reference (p, 0x4e01) == constantInterpolation;
                        Curve points;
                        for (const int x : children (p, 0x4e02))
                            if (const auto v = indirect (x, 0x1a02), at = rational (x, 0x1a03); v && at)
                                points.push_back ({ start + juce::jlimit (0.0, 1.0, *at) * length, std::max (0.0, *v), hold });
                        if (points.empty())
                            continue;
                        std::stable_sort (points.begin(), points.end(), [] (const CurvePoint& a, const CurvePoint& b) { return a.seconds < b.seconds; });
                        const bool flat = std::all_of (points.begin(), points.end(), [&points] (const CurvePoint& q) { return std::abs (q.value - points[0].value) < 1.0e-5; });
                        if (flat)
                            fixed = points[0].value;
                        else
                            curve = std::move (points);
                        return;
                    }
                }
            }

            /** Recorre un segmento que empieza en 'start' (segundos) y apunta sus tomas. */
            void evaluate (int segment, double start, const Context& c, int depth)
            {
                if (segment < 0 || depth > maxDepth || cancelled)
                    return;
                switch (classOf (segment))
                {
                    case sequence:
                    {
                        juce::int64 now = 0;                    // en unidades: sumar segundos arrastraría error
                        double pendingFade = 0.0;
                        bool cross = false;
                        for (const int part : children (segment, 0x1001))
                        {
                            const auto length = std::max<juce::int64> (0, integer (part, 0x0202).value_or (0));
                            const double at = start + static_cast<double> (now) / c.rate;
                            if (classOf (part) == transition)
                            {
                                now -= length;
                                pendingFade = static_cast<double> (length) / c.rate;
                                // Fundido de salida de lo que acaba de sonar
                                cross = ! c.out->empty() && std::abs (c.out->back().start + c.out->back().length - at) < 1.5 / c.rate;
                                if (cross)
                                    c.out->back().fadeOut = std::min (pendingFade, c.out->back().length);
                                continue;
                            }
                            const auto before = c.out->size();
                            evaluate (part, at, c, depth + 1);
                            if (pendingFade > 0.0 && c.out->size() > before)
                            {
                                auto& next = (*c.out)[before];
                                next.fadeIn = std::min (pendingFade, next.length);
                                if (cross && before > 0)
                                {
                                    // Fundido cruzado: aquí las tomas no se pisan. Se corta en medio, con un cruce muy corto
                                    auto& last = (*c.out)[before - 1];
                                    const double half = std::min ({ pendingFade / 2.0, last.length / 2.0, next.length / 2.0 });
                                    last.length -= half;
                                    last.fadeOut = 0.0;
                                    next.start += half;
                                    next.length -= half;
                                    for (auto& s : next.channels)
                                        s.offset += half;
                                    next.fadeIn = 0.0;
                                    report.note (u ("Los fundidos cruzados se han cambiado por un corte en su mitad: ") + next.channels[0].name);
                                }
                            }
                            pendingFade = 0.0;
                            now += length;
                        }
                        break;
                    }
                    case sourceClip:
                    {
                        const double length = static_cast<double> (integer (segment, 0x0202).value_or (0)) / c.rate;
                        Source s;
                        if (length > 0.0 && resolve (segment, c.rate, s))
                        {
                            Piece p;
                            p.start = start;
                            p.length = length;
                            p.gain = c.gain;
                            p.fadeIn = static_cast<double> (std::max<juce::int64> (0, integer (segment, 0x1202).value_or (0))) / c.rate;
                            p.fadeOut = static_cast<double> (std::max<juce::int64> (0, integer (segment, 0x1204).value_or (0))) / c.rate;
                            p.channels.push_back (std::move (s));
                            for (std::size_t i = 0; i < c.curves.size(); ++i)
                            {
                                double fixed = 1.0;
                                Curve curve;
                                readParameter (c.curves[i], c.spans[i].first, c.spans[i].second, fixed, curve);
                                if (p.curve.empty())
                                    p.curve = std::move (curve);
                                else
                                    for (auto& q : p.curve)
                                        q.value *= curveAt (curve, q.seconds);
                            }
                            c.out->push_back (std::move (p));
                        }
                        break;
                    }
                    case operationGroup:
                    {
                        const auto operation = reference (segment, 0x0b01);
                        const auto inputs = children (segment, 0x0b02);
                        if (inputs.empty())
                            break;
                        const double length = static_cast<double> (integer (segment, 0x0202).value_or (0)) / c.rate;
                        auto inner = c;
                        if (operation == gainOperation)
                        {
                            double fixed = 1.0;
                            Curve curve;
                            readParameter (segment, start, length, fixed, curve);
                            inner.gain *= fixed;
                            if (! curve.empty())
                            {
                                inner.curves.push_back (segment);
                                inner.spans.emplace_back (start, length);
                            }
                        }
                        else if (operation == combineOperation)
                        {
                            // Cada entrada es un canal de la misma toma
                            std::vector<Piece> all;
                            for (const int input : inputs)
                            {
                                std::vector<Piece> one;
                                inner.out = &one;
                                evaluate (input, start, inner, depth + 1);
                                for (std::size_t i = 0; i < one.size(); ++i)
                                    if (i < all.size())
                                        all[i].channels.insert (all[i].channels.end(), one[i].channels.begin(), one[i].channels.end());
                                    else
                                        all.push_back (std::move (one[i]));
                            }
                            for (auto& p : all)
                            {
                                if (length > 0.0 && all.size() == 1)
                                    p.length = length;          // Resolve solo pone bien la del conjunto
                                c.out->push_back (std::move (p));
                            }
                            break;
                        }
                        else if (operation != panOperation)
                            report.note (u ("Los efectos de las tomas no van en AAF de una forma que se pueda traer: suenan sin ellos."));
                        evaluate (inputs[0], start, inner, depth + 1);
                        break;
                    }
                    case selector:
                        if (const int selected = child (segment, 0x0f01); classOf (selected) == filler)
                            report.note (u ("Las tomas silenciadas no se importan."));
                        else
                            evaluate (selected, start, c, depth + 1);
                        break;
                    case nestedScope:
                        if (const auto slots = children (segment, 0x0c01); ! slots.empty())
                            evaluate (slots.back(), start, c, depth + 1);
                        break;
                    case essenceGroup:
                        if (const auto choices = children (segment, 0x0501); ! choices.empty())
                            evaluate (choices[0], start, c, depth + 1);
                        break;
                    default: break;
                }
            }

            /** Baja de mob en mob hasta el que tiene el audio. */
            bool resolve (int clip, double rate, Source& result)
            {
                double offset = static_cast<double> (integer (clip, 0x1201).value_or (0)) / rate;
                int channel = 0;
                juce::String name;
                for (int depth = 0; depth < maxDepth; ++depth)
                {
                    const auto id = idOf (bytes (clip, 0x1101));
                    const auto m = mobs.find (id);
                    if (m == mobs.end())
                    {
                        if (id != MobId {})
                            report.note (u ("Falta el audio de una toma: ") + (name.isNotEmpty() ? name : u ("sin nombre")));
                        return false;
                    }
                    const int mob = m->second;
                    if (name.isEmpty())
                        name = text (mob, 0x4402);
                    const auto slotId = integer (clip, 0x1102).value_or (0);
                    int slot = -1;
                    for (const int s : children (mob, 0x4403))
                        if (integer (s, 0x4801).value_or (-1) == slotId)
                            slot = s;
                    if (classOf (mob) == masterMob && slot >= 0)
                        channel = static_cast<int> (juce::jlimit<juce::int64> (0, 64, integer (slot, 0x4804).value_or (0)));
                    if (classOf (mob) == sourceMob)
                        if (const auto audio = essenceFile (mob, id, name); audio != juce::File())
                        {
                            result = { audio, channel, std::max (0.0, offset), name };
                            return true;
                        }
                    if (slot < 0 || ! descend (child (slot, 0x4803), rational (slot, 0x4b01).value_or (rate), offset, clip, 0))
                    {
                        report.note (u ("Falta el audio de una toma: ") + name);
                        return false;
                    }
                }
                return false;
            }

            /** La toma que hay en 'offset' (segundos) de un segmento de un mob de origen. */
            bool descend (int segment, double rate, double& offset, int& clip, int depth)
            {
                if (segment < 0 || depth > maxDepth || ! (rate > 0.0))
                    return false;
                switch (classOf (segment))
                {
                    case sourceClip:
                        clip = segment;
                        offset += static_cast<double> (integer (segment, 0x1201).value_or (0)) / rate;
                        return true;
                    case sequence:
                    {
                        double at = 0.0;
                        for (const int part : children (segment, 0x1001))
                        {
                            const double length = static_cast<double> (integer (part, 0x0202).value_or (0)) / rate;
                            if (classOf (part) != filler && offset < at + length + 1.0e-6)
                            {
                                offset -= at;
                                return descend (part, rate, offset, clip, depth + 1);
                            }
                            at += length;
                        }
                        return false;
                    }
                    case essenceGroup:
                        for (const int choice : children (segment, 0x0501))
                            if (descend (choice, rate, offset, clip, depth + 1))
                                return true;
                        return false;
                    case operationGroup:
                    {
                        const auto inputs = children (segment, 0x0b02);
                        return ! inputs.empty() && descend (inputs[0], rate, offset, clip, depth + 1);
                    }
                    default: return false;
                }
            }

            // --- Audio -------------------------------------------------------------------------------------
            juce::File essenceFile (int mob, const MobId& id, const juce::String& name)
            {
                if (const auto done = files.find (id); done != files.end())
                    return done->second;
                auto& result = files[id];
                const int descriptor = child (mob, 0x4701);
                if (const auto e = essences.find (id); e != essences.end())
                    result = extract (e->second, descriptor, name);
                else if (descriptor >= 0)
                    result = external (descriptor, name);
                return result;
            }

            juce::File target (const juce::String& name, const juce::String& extension) const
            {
                auto base = juce::File::createLegalFileName (name).trim().substring (0, 80);
                if (juce::File::createFileWithoutCheckingPath (base).hasFileExtension ("wav;aif;aiff;mxf;mp3;bwf"))
                    base = base.upToLastOccurrenceOf (".", false, false);
                return audioFolder.getNonexistentChildFile (base.isNotEmpty() ? base : juce::String ("audio"), extension, false);
            }

            bool goOn()
            {
                progress = std::min (0.49, progress + 0.002);
                cancelled = cancelled || (keepGoing != nullptr && ! keepGoing (progress));
                return ! cancelled;
            }

            juce::File extract (int essence, int descriptor, const juce::String& name)
            {
                // El nombre del dato es lo que sigue al byte de orden
                auto label = bytes (essence, 0x2702);
                if (label.getSize() < 3)
                    return {};
                const int stream = cfb.find (essence, utf16 ({ static_cast<const char*> (label.getData()) + 1, label.getSize() - 1 }));
                if (stream < 0)
                    return {};
                const auto size = cfb.getEntries()[static_cast<std::size_t> (stream)].size;
                juce::uint8 head[16] {};
                if (size < 16 || size > file.getSize() || ! cfb.read (stream, 0, head, 16))
                    return {};
                if (const auto space = audioFolder.getBytesFreeOnVolume(); space > 0 && size > space)
                {
                    report.note (u ("No queda sitio en el disco para ") + name);
                    return {};
                }
                const auto is = [&head] (const char* tag) { return std::memcmp (head, tag, 4) == 0; };
                const bool wav = is ("RIFF") || is ("RF64"), aiff = is ("FORM");
                if (head[0] == 0x06 && head[1] == 0x0e && head[2] == 0x2b && head[3] == 0x34)
                {
                    report.note (u ("El audio en MXF no se puede leer: ") + name + u (". Exporta el AAF con el audio en WAV."));
                    return {};
                }
                const auto out = target (name, aiff ? ".aif" : ".wav");
                std::unique_ptr<juce::AudioFormatWriter> writer;
                std::unique_ptr<juce::FileOutputStream> plain;
                const int bits = static_cast<int> (integer (descriptor, 0x3d01).value_or (0)), channels = static_cast<int> (integer (descriptor, 0x3d07).value_or (1));
                const double rate = rational (descriptor, 0x3d03).value_or (rational (descriptor, 0x3001).value_or (0.0));
                if (wav || aiff)
                {
                    plain = out.createOutputStream();
                    if (plain == nullptr)
                        return {};
                }
                else
                {
                    if ((bits != 16 && bits != 24 && bits != 32) || channels < 1 || channels > 64 || rate < 1000.0 || rate > 400000.0)
                    {
                        report.note (u ("Formato de audio que no se reconoce: ") + name);
                        return {};
                    }
                    writer = studio::createWavWriter (out, rate, std::min (channels, 2), true);
                    if (writer == nullptr)
                        return {};
                }
                const int frame = plain != nullptr ? 1 : channels * bits / 8;
                const int block = (1 << 18) / frame * frame;
                juce::HeapBlock<juce::uint8> data (static_cast<std::size_t> (block));
                bool failed = false;
                for (juce::int64 at = 0; at + frame <= size && ! failed;)
                {
                    const int n = static_cast<int> (std::min<juce::int64> (block, size - at)) / frame * frame;
                    failed = ! cfb.read (stream, at, data, n) || ! goOn();
                    if (failed)
                        break;
                    if (plain != nullptr)
                        failed = ! plain->write (data, static_cast<std::size_t> (n));
                    else
                    {
                        const int frames = n / frame, wide = bits / 8;
                        juce::AudioBuffer<float> audio (std::min (channels, 2), frames);
                        for (int c = 0; c < audio.getNumChannels(); ++c)
                            for (int i = 0; i < frames; ++i)
                            {
                                const auto* p = data + i * frame + c * wide;
                                const auto v = wide == 2 ? static_cast<juce::int32> (static_cast<juce::uint32> (p[0] | p[1] << 8) << 16)
                                             : wide == 3 ? static_cast<juce::int32> ((static_cast<juce::uint32> (p[0]) | static_cast<juce::uint32> (p[1]) << 8 | static_cast<juce::uint32> (p[2]) << 16) << 8)
                                                         : static_cast<juce::int32> (juce::ByteOrder::littleEndianInt (p));
                                audio.setSample (c, i, static_cast<float> (v / 2147483648.0));
                            }
                        failed = ! writer->writeFromAudioSampleBuffer (audio, 0, frames);
                    }
                    at += n;
                }
                if (plain != nullptr)
                    plain->flush();
                plain = nullptr;
                writer = nullptr;
                if (failed)
                {
                    out.deleteFile();
                    if (! cancelled)
                        report.note (u ("No se pudo sacar el audio de ") + name);
                    return {};
                }
                return out;
            }

            juce::File external (int descriptor, const juce::String& name)
            {
                juce::StringArray urls;
                for (const int locator : children (descriptor, 0x2f01))
                    if (classOf (locator) == networkLocator)
                        urls.add (text (locator, 0x4001));
                if (urls.isEmpty())
                    return {};                              // una cinta, o un origen sin archivo: se sigue bajando
                for (const auto& url : urls)
                    if (const auto found = locate (url); found != juce::File())
                    {
                        if (! audioInfo (found))
                        {
                            report.note (u ("Formato de audio que no se reconoce: ") + found.getFileName());
                            return {};
                        }
                        const auto copy = target (found.getFileNameWithoutExtension(), found.getFileExtension());
                        if (goOn() && found.copyFileTo (copy))
                            return copy;
                    }
                // No está: la toma se queda en su sitio y sonará en cuanto se copie el archivo en la carpeta Audio del proyecto
                const auto wanted = juce::File::createLegalFileName (juce::URL::removeEscapeChars (urls[0].replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false)));
                if (! audioFolder.getChildFile (wanted).hasFileExtension ("wav;aif;aiff;flac;mp3;bwf"))
                {
                    report.note (u ("El audio en MXF no se puede leer: ") + (wanted.isNotEmpty() ? wanted : name) + u (". Exporta el AAF con el audio en WAV."));
                    return {};
                }
                report.missingAudio.addIfNotAlreadyThere (wanted);
                return audioFolder.getChildFile (wanted);
            }

            /** El archivo donde dice el AAF (solo en este ordenador: nunca por la red) o, si no, junto a él. */
            juce::File locate (const juce::String& url)
            {
                auto path = url.trim().replaceCharacter ('\\', '/');
                const bool isUrl = path.startsWithIgnoreCase ("file:");
                if (isUrl)
                {
                    path = path.substring (5);
                    if (path.startsWithIgnoreCase ("//localhost/"))
                        path = path.substring (11);
                    else if (path.startsWith ("///"))
                        path = path.substring (2);
                    path = juce::URL::removeEscapeChars (path.replace ("+", "%2B"));
                }
                const auto name = path.fromLastOccurrenceOf ("/", false, false);
                if (name.isEmpty())
                    return {};
                const bool network = path.startsWith ("//");
               #if JUCE_WINDOWS
                if (path.startsWithChar ('/') && path.length() > 2 && path[2] == ':')
                    path = path.substring (1);
                const auto native = path.replaceCharacter ('/', '\\');
               #else
                const auto native = path;
               #endif
                if (! network && juce::File::isAbsolutePath (native))
                    if (const juce::File there (native); there.existsAsFile())
                        return there;
                // En su carpeta y las de dentro: se miran una vez
                if (! indexed)
                {
                    indexed = true;
                    int looked = 0;
                    for (const auto& entry : juce::RangedDirectoryIterator (file.getParentDirectory(), true, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.bwf", juce::File::findFiles))
                    {
                        if (++looked > 20000)
                            break;
                        if (! entry.getFile().isAChildOf (audioFolder))
                            nearby.emplace (entry.getFile().getFileName().toLowerCase(), entry.getFile());
                    }
                }
                const auto found = nearby.find (juce::File::createLegalFileName (name).toLowerCase());
                return found != nearby.end() ? found->second : juce::File();
            }

            // --- A pistas de aquí --------------------------------------------------------------------------
            /** Un archivo con justo los canales que usa la toma. */
            juce::File withChannels (const std::vector<Source>& channels)
            {
                if (! channels[0].file.existsAsFile())
                    return channels[0].file;                // falta: ya se ha dicho
                const auto info = audioInfo (channels[0].file);
                if (! info)
                    return {};
                if (channels.size() == 1 && (channels[0].channel == 0 || channels[0].channel > info->channels || info->channels == 1))
                    return channels[0].file;
                juce::String key;
                for (std::size_t i = 0; i < std::min<std::size_t> (2, channels.size()); ++i)
                    key << channels[i].file.getFullPathName() << "|" << channels[i].channel << "|";
                if (channels.size() > 2)
                    report.note (u ("De las tomas de más de dos canales solo se traen los dos primeros: ") + channels[0].name);
                if (const auto done = mixed.find (key); done != mixed.end())
                    return done->second;
                auto& result = mixed[key];
                // Dos canales del mismo archivo estéreo, en su orden: el propio archivo
                if (channels.size() >= 2 && info->channels == 2 && channels[0].file == channels[1].file && channels[0].channel <= 1 && channels[1].channel != 1)
                    return result = channels[0].file;

                std::vector<std::unique_ptr<juce::AudioFormatReader>> readers;
                juce::int64 length = 0;
                for (std::size_t i = 0; i < std::min<std::size_t> (2, channels.size()); ++i)
                {
                    readers.emplace_back (formats.createReaderFor (channels[i].file));
                    if (readers.back() == nullptr || std::abs (readers.back()->sampleRate - info->sampleRate) > 0.5)
                        return result = channels[0].file;
                    length = std::max (length, readers.back()->lengthInSamples);
                }
                const auto out = target (channels[0].name, ".wav");
                auto writer = studio::createWavWriter (out, info->sampleRate, static_cast<int> (readers.size()), true);
                if (writer == nullptr)
                    return {};
                constexpr int block = 1 << 16;
                juce::AudioBuffer<float> audio (static_cast<int> (readers.size()), block);
                bool ok = true;
                for (juce::int64 at = 0; at < length && ok; at += block)
                {
                    const int n = static_cast<int> (std::min<juce::int64> (block, length - at));
                    for (std::size_t i = 0; i < readers.size(); ++i)
                    {
                        // Todos los canales de la fuente, y de ahí el que toca
                        juce::AudioBuffer<float> all (std::min (64, static_cast<int> (readers[i]->numChannels)), n);
                        all.clear();
                        std::vector<float*> pointers (static_cast<std::size_t> (all.getNumChannels()));
                        for (std::size_t k = 0; k < pointers.size(); ++k)
                            pointers[k] = all.getWritePointer (static_cast<int> (k));
                        ok = ok && readers[i]->read (pointers.data(), all.getNumChannels(), at, n);
                        const int from = juce::jlimit (0, all.getNumChannels() - 1, channels[i].channel - 1);
                        audio.copyFrom (static_cast<int> (i), 0, all, from, 0, n);
                    }
                    ok = ok && writer->writeFromAudioSampleBuffer (audio, 0, n) && goOn();
                }
                writer = nullptr;
                if (! ok)
                {
                    out.deleteFile();
                    return {};
                }
                return result = out;
            }

            void place (Track& t, std::vector<Piece>& pieces)
            {
                Curve moving;                                   // la ganancia que cambia dentro de las tomas pasa a ser volumen de la pista
                for (auto& p : pieces)
                {
                    const auto source = withChannels (p.channels);
                    const bool absent = source != juce::File() && ! source.existsAsFile();
                    const auto info = source != juce::File() && ! absent ? audioInfo (source) : std::nullopt;
                    if (! info && ! absent)
                        continue;
                    Clip c;
                    c.file = source;
                    c.name = p.channels[0].name;
                    c.start = p.start;
                    c.offset = p.channels[0].offset;
                    c.length = absent ? p.length : std::min (p.length, info->seconds - c.offset);
                    if (c.length <= 0.0 || c.start < 0.0)
                        continue;
                    c.fadeIn = p.fadeIn;
                    c.fadeOut = c.length < p.length - 0.001 ? 0.0 : p.fadeOut;
                    c.gainDb = 20.0 * std::log10 (std::max (1.0e-5, p.gain));
                    if (c.gainDb < static_cast<double> (studio::minClipGainDb) || c.gainDb > static_cast<double> (studio::maxClipGainDb))
                        report.note (u ("La ganancia de alguna toma pasa de lo que se puede poner aquí (−24 a +12 dB): ") + c.name);
                    if (! p.curve.empty())
                    {
                        moving.push_back ({ p.start, curveAt (p.curve, p.start), false });
                        for (const auto& q : p.curve)
                            if (q.seconds > p.start && q.seconds < p.start + p.length)
                                moving.push_back (q);
                        moving.push_back ({ p.start + p.length, curveAt (p.curve, p.start + p.length), true });
                    }
                    else if (! moving.empty())
                        moving.push_back ({ p.start, 1.0, true });
                    t.clips.push_back (std::move (c));
                }
                if (moving.empty())
                    return;
                if (moving.front().seconds > 0.0)
                    moving.insert (moving.begin(), { 0.0, 1.0, true });
                for (auto& p : moving)
                    p.value *= t.volumeCurve.empty() ? t.volume : curveAt (t.volumeCurve, p.seconds);
                t.volumeCurve = std::move (moving);
            }

            void readMarkers (int slot)
            {
                const double rate = rational (slot, 0x4901).value_or (0.0);
                const int segment = child (slot, 0x4803);
                if (! (rate > 0.0) || segment < 0)
                    return;
                for (const int m : children (segment, 0x1001))
                    if (classOf (m) == commentMarker || classOf (m) == descriptiveMarker)
                        if (const auto at = integer (m, 0x0601); at && *at >= 0 && song.markers.size() < 1000)
                            song.markers.push_back ({ static_cast<double> (*at) / rate, text (m, 0x0602).upToFirstOccurrenceOf ("\n", false, false).trim() });
            }

            juce::File file, audioFolder;
            Song& song;
            const KeepGoing& keepGoing;
            Report& report;
            CompoundReader cfb;
            juce::AudioFormatManager formats;
            std::map<int, std::vector<Property>> known;
            std::map<MobId, int> mobs, essences;
            std::map<MobId, juce::File> files;
            std::map<juce::String, juce::File> mixed, nearby;
            bool indexed = false, cancelled = false;
            double progress = 0.0;
        };
    }

    juce::String readAaf (const juce::File& file, const juce::File& audioFolder, Song& song, const KeepGoing& keepGoing, Report& report)
    {
        return Reader (file, audioFolder, song, keepGoing, report).read();
    }
}
