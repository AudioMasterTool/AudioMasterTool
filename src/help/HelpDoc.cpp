#include "help/HelpDoc.h"

#include <cctype>

namespace amt::help
{
    namespace
    {
        std::string_view trim (std::string_view s)
        {
            while (! s.empty() && (s.front() == ' ' || s.front() == '\t'))
                s.remove_prefix (1);
            while (! s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
                s.remove_suffix (1);
            return s;
        }

        bool startsWith (std::string_view s, std::string_view prefix)
        {
            return s.substr (0, prefix.size()) == prefix;
        }

        std::vector<std::string> words (std::string_view folded)
        {
            std::vector<std::string> out;
            std::string current;
            for (const char c : folded)
            {
                if (c == ' ' || c == '\t' || c == '\n')
                {
                    if (! current.empty())
                        out.push_back (std::move (current));
                    current.clear();
                }
                else
                {
                    current += c;
                }
            }
            if (! current.empty())
                out.push_back (std::move (current));
            return out;
        }
    }

    std::vector<Topic> parse (std::string_view markdown)
    {
        std::vector<Topic> topics;
        size_t pos = 0;
        // BOM de UTF-8
        if (startsWith (markdown, "\xEF\xBB\xBF"))
            pos = 3;

        while (pos < markdown.size())
        {
            auto end = markdown.find ('\n', pos);
            if (end == std::string_view::npos)
                end = markdown.size();
            const auto line = trim (markdown.substr (pos, end - pos));
            pos = end + 1;
            if (line.empty())
                continue;

            if (startsWith (line, "# "))
            {
                topics.push_back ({ std::string (trim (line.substr (2))), {} });
                continue;
            }
            if (topics.empty())
                continue;   // texto antes del primer tema: se ignora

            Block block;
            if (startsWith (line, "## "))
            {
                block.kind = BlockKind::heading;
                block.text = std::string (trim (line.substr (3)));
            }
            else if (startsWith (line, "- ") || startsWith (line, "* "))
            {
                block.kind = BlockKind::bullet;
                block.text = std::string (trim (line.substr (2)));
            }
            else
            {
                block.text = std::string (line);
            }
            if (! block.text.empty())
                topics.back().blocks.push_back (std::move (block));
        }
        return topics;
    }

    std::string stripMarks (std::string_view text)
    {
        std::string out;
        out.reserve (text.size());
        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == '*' && i + 1 < text.size() && text[i + 1] == '*')
            {
                ++i;
                continue;
            }
            out += text[i];
        }
        return out;
    }

    std::string fold (std::string_view utf8)
    {
        const auto plain = stripMarks (utf8);
        std::string out;
        out.reserve (plain.size());
        for (size_t i = 0; i < plain.size(); ++i)
        {
            const auto c = static_cast<unsigned char> (plain[i]);
            if (c == 0xC3 && i + 1 < plain.size())
            {
                const auto d = static_cast<unsigned char> (plain[i + 1]);
                char mapped = 0;
                switch (d)
                {
                    case 0xA0: case 0xA1: case 0xA2: case 0xA4: case 0x80: case 0x81: case 0x82: case 0x84: mapped = 'a'; break;
                    case 0xA8: case 0xA9: case 0xAA: case 0xAB: case 0x88: case 0x89: case 0x8A: case 0x8B: mapped = 'e'; break;
                    case 0xAC: case 0xAD: case 0xAE: case 0xAF: case 0x8C: case 0x8D: case 0x8E: case 0x8F: mapped = 'i'; break;
                    case 0xB2: case 0xB3: case 0xB4: case 0xB6: case 0x92: case 0x93: case 0x94: case 0x96: mapped = 'o'; break;
                    case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0x99: case 0x9A: case 0x9B: case 0x9C: mapped = 'u'; break;
                    case 0xB1: case 0x91: mapped = 'n'; break;
                    case 0xA7: case 0x87: mapped = 'c'; break;
                    default: break;
                }
                if (mapped != 0)
                {
                    out += mapped;
                    ++i;
                    continue;
                }
                out += plain[i];
                continue;
            }
            out += c < 0x80 ? static_cast<char> (std::tolower (c)) : plain[i];
        }
        return out;
    }

    bool contains (std::string_view text, std::string_view query)
    {
        const auto haystack = fold (text);
        const auto needles = words (fold (query));
        for (const auto& w : needles)
            if (haystack.find (w) == std::string::npos)
                return false;
        return true;
    }

    bool matches (const Topic& topic, std::string_view query)
    {
        const auto needles = words (fold (query));
        if (needles.empty())
            return true;
        std::string all = topic.title;
        for (const auto& b : topic.blocks)
        {
            all += '\n';
            all += b.text;
        }
        const auto haystack = fold (all);
        for (const auto& w : needles)
            if (haystack.find (w) == std::string::npos)
                return false;
        return true;
    }

    std::string summary (const Topic& topic)
    {
        for (const auto& b : topic.blocks)
            if (b.kind == BlockKind::paragraph)
                return stripMarks (b.text);
        return {};
    }

    const Topic* findTopic (const std::vector<Topic>& topics, std::string_view title)
    {
        for (const auto& t : topics)
            if (t.title == title)
                return &t;
        return nullptr;
    }
    std::optional<Practice> practiceOf (const Block& block)
    {
        if (block.kind != BlockKind::paragraph || ! startsWith (block.text, ">"))
            return std::nullopt;
        const auto body = trim (std::string_view (block.text).substr (1));
        const auto bar = body.find ('|');
        if (bar == std::string_view::npos)
            return std::nullopt;
        Practice p;
        p.target = std::string (trim (body.substr (0, bar)));
        p.text = std::string (trim (body.substr (bar + 1)));
        if (p.target.empty() || p.text.empty())
            return std::nullopt;
        return p;
    }

    bool isSectionTitle (std::string_view title)
    {
        // Bloques del curso: «Bloque 1 · ...» en español y «Block 1 · ...» en inglés
        return startsWith (title, "Bloque") || startsWith (title, "Block");
    }

    bool isDeeperHeading (std::string_view heading)
    {
        return heading == "Para saber más" || heading == "Going deeper";
    }

    bool isPracticeHeading (std::string_view heading)
    {
        return heading == "Practica" || heading == "Practice";
    }

    std::pair<size_t, size_t> deeperRange (const Topic& lesson)
    {
        const auto& b = lesson.blocks;
        for (size_t i = 0; i < b.size(); ++i)
        {
            if (b[i].kind != BlockKind::heading || ! isDeeperHeading (b[i].text))
                continue;
            size_t end = i + 1;
            while (end < b.size() && ! (b[end].kind == BlockKind::heading && isPracticeHeading (b[end].text)))
                ++end;
            return { i, end };
        }
        return { 0, 0 };
    }
}
