#include "sfz/SfzFile.h"

#include "parser/Parser.h"
#include "parser/ParserListener.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <tuple>

namespace amt::sfzfile
{
    namespace
    {
        constexpr const char* changesHeader = "AudioMasterTool teclas 1";

        // fs es el que haya elegido sfizz (std::filesystem o ghc::filesystem).
        fs::path toPath (const std::string& utf8) { return fs::u8path (utf8); }
        std::string toUtf8 (const fs::path& path) { return path.u8string(); }

        std::string lower (std::string text)
        {
            std::transform (text.begin(), text.end(), text.begin(),
                            [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });
            return text;
        }

        std::string trimmed (const std::string& text)
        {
            const auto first = text.find_first_not_of (" \t\r\n");
            if (first == std::string::npos)
                return {};
            return text.substr (first, text.find_last_not_of (" \t\r\n") - first + 1);
        }

        int clampKey (int key) { return std::min (127, std::max (0, key)); }

        /** Teclas tal como las escribe el archivo (antes de note_offset). */
        struct Keys
        {
            int low = 0, high = 127, root = 60;
            bool onKeyboard = true, rootFromSample = false;
        };

        void readKeys (Keys& keys, const std::string& name, const std::string& value)
        {
            const int note = noteFromText (value);
            if (name == "lokey")
            {
                keys.low = note >= 0 ? note : 0;
            }
            else if (name == "hikey")
            {
                keys.onKeyboard = note >= 0;
                keys.high = note >= 0 ? note : 127;
            }
            else if (name == "key")
            {
                keys.onKeyboard = note >= 0;
                keys.low = keys.high = keys.root = note >= 0 ? note : 60;
            }
            else if (name == "pitch_keycenter")
            {
                keys.rootFromSample = value == "sample";
                if (! keys.rootFromSample && note >= 0)
                    keys.root = note;
            }
        }

        bool isKeyCrossfade (const std::string& name)
        {
            return name == "xfin_lokey" || name == "xfin_hikey" || name == "xfout_lokey" || name == "xfout_hikey";
        }

        /** Nombre legible de una muestra: sin carpeta ni extensión. */
        std::string stemOf (const std::string& sample)
        {
            const auto slash = sample.find_last_of ('/');
            auto name = slash == std::string::npos ? sample : sample.substr (slash + 1);
            if (const auto dot = name.find_last_of ('.'); dot != std::string::npos && dot > 0)
                name.erase (dot);
            return name;
        }

        /** Lo que tienen en común los nombres de las muestras, sin cortar una letra UTF-8 ni dejar restos. */
        std::string commonName (const std::vector<std::string>& names)
        {
            if (names.empty())
                return {};

            auto common = names.front();
            for (const auto& n : names)
            {
                std::size_t same = 0;
                while (same < common.size() && same < n.size() && common[same] == n[same])
                    ++same;
                common.resize (same);
            }
            while (! common.empty() && (static_cast<unsigned char> (common.back()) & 0xc0) == 0x80)
                common.pop_back();
            if (! common.empty() && static_cast<unsigned char> (common.back()) >= 0xc0)
                common.pop_back();
            if (common != names.front())
                while (! common.empty() && std::string (" _-.(").find (common.back()) != std::string::npos)
                    common.pop_back();

            // «Bombo_v» (de Bombo_v1, Bombo_v2) es «Bombo»: se quita la marca de capa o de repetición.
            for (const std::string mark : { "vl", "rr", "v" })
            {
                const auto size = mark.size();
                if (common != names.front() && common.size() > size + 2 && lower (common.substr (common.size() - size)) == mark
                    && std::string (" _-").find (common[common.size() - size - 1]) != std::string::npos)
                {
                    common.resize (common.size() - size - 1);
                    break;
                }
            }
            return common.size() >= 2 ? common : names.front();
        }

        std::string readTextFile (const fs::path& file, std::uintmax_t maxSize)
        {
            std::error_code ec;
            if (! fs::is_regular_file (file, ec) || fs::file_size (file, ec) > maxSize || ec)
                return {};
            std::ifstream in (file, std::ios::binary);
            std::ostringstream text;
            text << in.rdbuf();
            return text.str();
        }

        std::string withoutComments (std::string xml)
        {
            for (std::size_t start = 0; (start = xml.find ("<!--", start)) != std::string::npos;)
            {
                const auto end = xml.find ("-->", start + 4);
                xml.erase (start, end == std::string::npos ? std::string::npos : end + 3 - start);
            }
            return xml;
        }

        std::string attributeOf (const std::string& tag, const std::string& name)
        {
            const std::regex pattern ("\\s" + name + "\\s*=\\s*\"([^\"]*)\"");
            std::smatch match;
            return std::regex_search (tag, match, pattern) ? match[1].str() : std::string();
        }

        class Collector final : public ::sfz::ParserListener
        {
        public:
            Collector (Document& d, FileCache& c, std::string folderPath)
                : document (d), cache (c), folder (std::move (folderPath)) {}

            void onParseFullBlock (const std::string& header, const std::vector<::sfz::Opcode>& opcodes) override
            {
                Block block;
                block.header = header;
                block.opcodes.reserve (opcodes.size());
                for (const auto& o : opcodes)
                    block.opcodes.emplace_back (std::string (o.name), std::string (o.value));

                if (header == "control")
                {
                    defaultPath.clear();
                    for (const auto& [name, value] : block.opcodes)
                    {
                        if (name == "default_path")
                            defaultPath = value;
                        else if (name == "note_offset")
                            noteOffset = std::atoi (value.c_str());
                        else if (name == "octave_offset")
                            octaveOffset = std::atoi (value.c_str());
                    }
                }
                else if (header == "global")
                {
                    global = block.opcodes;
                    master.clear();
                    group.clear();
                }
                else if (header == "master")
                {
                    master = block.opcodes;
                    group.clear();
                }
                else if (header == "group")
                {
                    group = block.opcodes;
                }
                else if (header == "region")
                {
                    addZone (block.opcodes);
                }

                document.blocks.push_back (std::move (block));
            }

            void onParseError (const ::sfz::SourceRange&, const std::string& message) override
            {
                const std::string prefix = "Cannot open file for reading: ";
                if (message.compare (0, prefix.size(), prefix) == 0)
                    document.missingIncludes.push_back (message.substr (prefix.size()));
            }

        private:
            using Opcodes = std::vector<std::pair<std::string, std::string>>;

            void addZone (const Opcodes& region)
            {
                Zone zone;
                Keys keys;
                std::map<std::string, int> crossfades;
                std::string sample, regionLabel, groupLabel, masterLabel, last, lastLow, lastHigh, down, up, previous;

                for (const Opcodes* level : std::initializer_list<const Opcodes*> { &global, &master, &group, &region })
                {
                    for (const auto& [name, value] : *level)
                    {
                        readKeys (keys, name, value);
                        if (name == "sample")             sample = defaultPath + trimmed (value);
                        else if (name == "region_label")  regionLabel = value;
                        else if (name == "group_label")   groupLabel = value;
                        else if (name == "master_label")  masterLabel = value;
                        else if (name == "sw_last")       last = value;
                        else if (name == "sw_lolast")     lastLow = value;
                        else if (name == "sw_hilast")     lastHigh = value;
                        else if (name == "sw_down")       down = value;
                        else if (name == "sw_up")         up = value;
                        else if (name == "sw_previous")   previous = value;
                        else if (name == "transpose")     zone.transpose = std::atoi (value.c_str());
                        else if (isKeyCrossfade (name) && noteFromText (value) >= 0)
                            crossfades[name] = noteFromText (value);
                    }
                }

                // Los generadores se escriben sin carpeta aunque haya default_path.
                const auto star = sample.size() > defaultPath.size() ? sample[defaultPath.size()] : '\0';
                if (star == '*')
                    sample.erase (0, defaultPath.size());
                std::replace (sample.begin(), sample.end(), '\\', '/');

                zone.sample = sample;
                zone.crossfades.assign (crossfades.begin(), crossfades.end());
                zone.label = ! regionLabel.empty() ? regionLabel : ! groupLabel.empty() ? groupLabel : masterLabel;
                for (const auto& part : { last, lastLow, lastHigh, down, up, previous })
                    if (! part.empty())
                        zone.articulation += (zone.articulation.empty() ? "" : " ") + part;

                zone.keyOffset = 12 * octaveOffset + noteOffset;
                const bool wholeKeyboard = keys.low == 0 && keys.high == 127;   // sfizz no desplaza el rango por defecto
                zone.low  = wholeKeyboard ? 0   : clampKey (keys.low + zone.keyOffset);
                zone.high = wholeKeyboard ? 127 : clampKey (keys.high + zone.keyOffset);
                zone.root = clampKey (keys.root + zone.keyOffset);
                zone.onKeyboard = keys.onKeyboard;
                zone.rootFromSample = keys.rootFromSample;
                zone.available = sample.empty() ? false
                                                : sample[0] == '*' || cache.exists (folder + "/" + sample);
                document.zones.push_back (std::move (zone));
            }

            Document& document;
            FileCache& cache;
            std::string folder, defaultPath;
            int noteOffset = 0, octaveOffset = 0;
            Opcodes global, master, group;
        };

        const KeyChange* changeFor (const std::vector<KeyChange>& changes, std::size_t zone, const std::string& sample)
        {
            for (const auto& c : changes)
                if (c.zone == static_cast<int> (zone) && c.sample == sample)
                    return &c;
            return nullptr;
        }
    }

    // =========================================================================
    int Document::availableZones() const
    {
        return static_cast<int> (std::count_if (zones.begin(), zones.end(), [] (const Zone& z) { return z.available; }));
    }

    std::vector<std::string> Document::missingSamples() const
    {
        std::vector<std::string> result;
        std::set<std::string> seen;
        for (const auto& z : zones)
            if (! z.available && ! z.sample.empty() && seen.insert (z.sample).second)
                result.push_back (z.sample);
        return result;
    }

    bool FileCache::exists (const std::string& path)
    {
        const auto normal = toPath (path).lexically_normal();
        const auto folder = toUtf8 (normal.parent_path());

        auto it = folders.find (folder);
        if (it == folders.end())
        {
            std::vector<std::string> names;
            std::error_code ec;
            for (fs::directory_iterator i (normal.parent_path(), ec), end; ! ec && i != end; i.increment (ec))
                names.push_back (lower (toUtf8 (i->path().filename())));

            // Como en Windows, las mayúsculas de las carpetas no importan (sfizz tampoco las mira).
            if (names.empty() && ! fs::exists (normal.parent_path(), ec))
            {
                const auto parent = normal.parent_path().parent_path();
                const auto wanted = lower (toUtf8 (normal.parent_path().filename()));
                if (parent != normal.parent_path() && ! wanted.empty() && exists (toUtf8 (normal.parent_path())))
                    for (fs::directory_iterator i (parent, ec), end; ! ec && i != end; i.increment (ec))
                        if (lower (toUtf8 (i->path().filename())) == wanted)
                        {
                            std::error_code inner;
                            for (fs::directory_iterator j (i->path(), inner); ! inner && j != end; j.increment (inner))
                                names.push_back (lower (toUtf8 (j->path().filename())));
                        }
            }

            std::sort (names.begin(), names.end());
            it = folders.emplace (folder, std::move (names)).first;
        }

        return std::binary_search (it->second.begin(), it->second.end(), lower (toUtf8 (normal.filename())));
    }

    std::string comparablePath (const std::string& path)
    {
        auto text = toPath (path).lexically_normal().generic_u8string();
        return lower (text);
    }

    int noteFromText (const std::string& raw)
    {
        const auto text = lower (trimmed (raw));
        if (text.empty())
            return -1;

        if (std::isdigit (static_cast<unsigned char> (text[0])))
        {
            const int value = std::atoi (text.substr (0, 6).c_str());
            return std::min (value, 127);
        }

        if (text[0] < 'a' || text[0] > 'g')
            return -1;

        constexpr int offsets[] = { 9, 11, 0, 2, 4, 5, 7 };
        int note = offsets[text[0] - 'a'];
        std::size_t pos = 1;
        if (pos < text.size() && (text[pos] == '#' || text[pos] == 'b'))
            note += text[pos++] == '#' ? 1 : -1;

        if (pos >= text.size())
            return -1;
        const auto digits = text.substr (pos);
        const std::size_t firstDigit = digits[0] == '-' ? 1 : 0;
        if (firstDigit >= digits.size() || ! std::isdigit (static_cast<unsigned char> (digits[firstDigit])))
            return -1;

        note += 12 * (std::atoi (digits.substr (0, 4).c_str()) + 1);
        return note >= 0 && note <= 127 ? note : -1;
    }

    std::map<std::string, std::string> bankDefinitions (const std::string& sfzPath)
    {
        std::map<std::string, std::string> result;
        try
        {
            const auto file = toPath (sfzPath);
            const auto fileName = lower (toUtf8 (file.filename()));
            auto folder = file.parent_path();

            for (int level = 0; level < 3 && ! folder.empty(); ++level)
            {
                std::vector<fs::path> banks;
                std::error_code ec;
                for (fs::directory_iterator i (folder, ec), end; ! ec && i != end; i.increment (ec))
                {
                    const auto name = lower (toUtf8 (i->path().filename()));
                    if (name.size() > 9 && name.compare (name.size() - 9, 9, ".bank.xml") == 0)
                        banks.push_back (i->path());
                }
                std::sort (banks.begin(), banks.end());

                for (const auto& bank : banks)
                {
                    const auto text = withoutComments (readTextFile (bank, 4 * 1024 * 1024));

                    // Las definiciones de fuera de los programas valen para todos; las de dentro de un
                    // <AriaProgram>, solo para el archivo que nombra ese programa.
                    static const std::regex tags ("<(/?)(Define|AriaProgram|AriaElement)\\b[^<>]*>");
                    std::map<std::string, std::string> inProgram;
                    bool insideProgram = false, programMatches = false;

                    for (std::sregex_iterator i (text.begin(), text.end(), tags), end; i != end; ++i)
                    {
                        const auto tag = i->str();
                        const auto kind = (*i)[2].str();
                        const bool closing = (*i)[1].length() > 0;

                        if (kind == "Define")
                        {
                            auto name = attributeOf (tag, "name");
                            if (! name.empty() && name[0] == '$')
                                name.erase (0, 1);
                            if (! name.empty())
                                (insideProgram ? inProgram : result)[name] = attributeOf (tag, "value");
                        }
                        else if (kind == "AriaProgram")
                        {
                            if (closing && programMatches)
                                for (const auto& [name, value] : inProgram)
                                    result[name] = value;
                            insideProgram = ! closing && tag[tag.size() - 2] != '/';
                            programMatches = false;
                            inProgram.clear();
                        }
                        else if (kind == "AriaElement")
                        {
                            auto element = attributeOf (tag, "path");
                            std::replace (element.begin(), element.end(), '\\', '/');
                            const auto slash = element.find_last_of ('/');
                            programMatches = programMatches
                                || lower (slash == std::string::npos ? element : element.substr (slash + 1)) == fileName;
                        }
                    }
                }

                if (! banks.empty())
                    break;      // manda el banco más cercano
                if (folder == folder.parent_path())
                    break;
                folder = folder.parent_path();
            }
        }
        catch (const std::exception&)
        {
            result.clear();
        }
        return result;
    }

    bool read (const std::string& path, Document& document, FileCache& cache)
    {
        document = {};
        try
        {
            const auto file = toPath (path);
            std::error_code ec;
            if (! fs::is_regular_file (file, ec))
                return false;

            Collector collector (document, cache, toUtf8 (file.parent_path()));
            ::sfz::Parser parser;
            for (const auto& [name, value] : bankDefinitions (path))
                parser.addExternalDefinition (name, value);
            parser.setListener (&collector);
            parser.parseFile (file);

            const auto self = comparablePath (path);
            for (const auto& included : parser.getIncludedFiles())
            {
                // sfizz guarda estas rutas en la codificación del sistema, no en UTF-8.
                const auto utf8 = toUtf8 (fs::path (included));
                if (comparablePath (utf8) != self)
                    document.includes.push_back (utf8);
            }
            std::sort (document.includes.begin(), document.includes.end());
            return true;
        }
        catch (const std::exception&)
        {
            // Rutas que el sistema no puede representar: se trata como ilegible.
            document = {};
            return false;
        }
    }

    // =========================================================================
    int applyChanges (Document& document, const std::vector<KeyChange>& changes)
    {
        int applied = 0;
        for (std::size_t i = 0; i < document.zones.size(); ++i)
        {
            auto& zone = document.zones[i];
            if (const auto* c = changeFor (changes, i, zone.sample))
            {
                zone.low = c->low;
                zone.high = c->high;
                zone.onKeyboard = c->onKeyboard;
                zone.transpose += c->transpose;
                if (! c->keepRoot)
                {
                    zone.root = c->root;
                    zone.rootFromSample = false;
                }
                ++applied;
            }
        }
        return applied;
    }

    std::string textWithChanges (const Document& document, const std::vector<KeyChange>& changes)
    {
        std::ostringstream out;
        std::size_t zoneIndex = 0;

        for (const auto& block : document.blocks)
        {
            out << '<' << block.header << ">\n";
            for (const auto& [name, value] : block.opcodes)
                out << name << '=' << value << '\n';

            if (block.header != "region")
                continue;

            if (zoneIndex < document.zones.size())
            {
                const auto& zone = document.zones[zoneIndex];
                if (const auto* c = changeFor (changes, zoneIndex, zone.sample))
                {
                    // sfizz suma note_offset al final (salvo al rango completo): aquí se descuenta.
                    // Estas líneas van las últimas de la región, así que mandan sobre las heredadas.
                    if (c->onKeyboard)
                    {
                        const bool whole = c->low == 0 && c->high == 127;
                        out << "lokey=" << (whole ? 0   : clampKey (c->low - zone.keyOffset)) << '\n'
                            << "hikey=" << (whole ? 127 : clampKey (c->high - zone.keyOffset)) << '\n';
                    }
                    else
                    {
                        out << "lokey=0\nhikey=-1\n";
                    }
                    if (! c->keepRoot)
                        out << "pitch_keycenter=" << clampKey (c->root - zone.keyOffset) << '\n';
                    if (c->transpose != 0)
                        out << "transpose=" << zone.transpose + c->transpose << '\n';

                    // Los fundidos por tecla acompañan a la zona si se mueve entera; si cambia de tamaño, se quitan.
                    const bool moved = c->onKeyboard && c->low - zone.low == c->high - zone.high;
                    for (const auto& [name, key] : zone.crossfades)
                        out << name << '=' << (moved ? clampKey (key + c->low - zone.low)
                                                     : name.compare (0, 4, "xfin") == 0 ? 0 : 127) << '\n';
                }
            }
            ++zoneIndex;
        }
        return out.str();
    }

    std::vector<Sound> groupSounds (const Document& document)
    {
        std::map<std::tuple<bool, int, int, int, bool, std::string, std::string>, std::size_t> positions;
        std::vector<Sound> sounds;

        for (std::size_t i = 0; i < document.zones.size(); ++i)
        {
            const auto& z = document.zones[i];
            if (! z.available)
                continue;

            const auto key = std::make_tuple (! z.onKeyboard, z.low, z.high, z.root, z.rootFromSample, z.articulation, z.label);
            const auto [it, isNew] = positions.emplace (key, sounds.size());
            if (isNew)
            {
                Sound s;
                s.name = z.label;
                s.articulation = z.articulation;
                s.low = z.low;
                s.high = z.high;
                s.root = z.root;
                s.onKeyboard = z.onKeyboard;
                s.rootFromSample = z.rootFromSample;
                sounds.push_back (std::move (s));
            }
            sounds[it->second].zones.push_back (static_cast<int> (i));
        }

        for (auto& s : sounds)
        {
            if (! s.name.empty())
                continue;
            std::vector<std::string> names;
            for (const int z : s.zones)
                names.push_back (stemOf (document.zones[static_cast<std::size_t> (z)].sample));
            s.name = commonName (names);
            std::replace (s.name.begin(), s.name.end(), '_', ' ');
        }

        std::stable_sort (sounds.begin(), sounds.end(), [] (const Sound& a, const Sound& b)
        {
            return std::make_tuple (! a.onKeyboard, a.low, a.high) < std::make_tuple (! b.onKeyboard, b.low, b.high);
        });
        return sounds;
    }

    std::string changesFileFor (const std::string& sfzPath) { return sfzPath + ".amtteclas"; }

    std::string changesToText (const std::vector<KeyChange>& changes)
    {
        std::ostringstream out;
        out << changesHeader << '\n';
        for (const auto& c : changes)
            out << c.zone << ' ' << c.low << ' ' << c.high << ' ' << (c.keepRoot ? -1 : c.root) << ' '
                << (c.onKeyboard ? 1 : 0) << ' ' << c.transpose << ' ' << c.sample << '\n';
        return out.str();
    }

    bool changesFromText (const std::string& text, std::vector<KeyChange>& changes)
    {
        changes.clear();
        std::istringstream in (text);
        std::string line;
        if (! std::getline (in, line) || trimmed (line) != changesHeader)
            return false;

        while (std::getline (in, line))
        {
            if (trimmed (line).empty())
                continue;

            std::istringstream fields (line);
            KeyChange c;
            int onKeyboard = 1;
            if (! (fields >> c.zone >> c.low >> c.high >> c.root >> onKeyboard >> c.transpose))
                return false;
            std::getline (fields, c.sample);
            c.sample = trimmed (c.sample);

            if (c.zone < 0 || c.low < 0 || c.low > 127 || c.high < c.low || c.high > 127 || c.root < -1 || c.root > 127
                || c.transpose < -127 || c.transpose > 127)
                return false;
            c.keepRoot = c.root < 0;
            if (c.keepRoot)
                c.root = 60;
            c.onKeyboard = onKeyboard != 0;
            changes.push_back (std::move (c));
        }
        return true;
    }

    std::vector<KeyChange> loadChanges (const std::string& sfzPath)
    {
        std::vector<KeyChange> changes;
        try
        {
            if (! changesFromText (readTextFile (toPath (changesFileFor (sfzPath)), 16 * 1024 * 1024), changes))
                changes.clear();
        }
        catch (const std::exception&)
        {
            changes.clear();
        }
        return changes;
    }
}
