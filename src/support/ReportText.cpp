#include "support/ReportText.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace amt::support
{
    namespace
    {
        bool isContinuation (unsigned char c) noexcept { return (c & 0xC0) == 0x80; }

        /** Corta en 'n' bytes o antes, sin partir un carácter UTF-8. */
        std::size_t safeCut (const std::string& text, std::size_t n) noexcept
        {
            n = std::min (n, text.size());
            while (n > 0 && n < text.size() && isContinuation (static_cast<unsigned char> (text[n])))
                --n;
            return n;
        }

        /** Primer byte en o después de 'n' que empieza un carácter. */
        std::size_t safeStart (const std::string& text, std::size_t n) noexcept
        {
            while (n < text.size() && isContinuation (static_cast<unsigned char> (text[n])))
                ++n;
            return n;
        }

        char lowerAscii (char c) noexcept
        {
            return (c >= 'A' && c <= 'Z') ? static_cast<char> (c - 'A' + 'a') : c;
        }

        bool sameChar (char a, char b) noexcept
        {
            const char la = (a == '\\') ? '/' : lowerAscii (a);
            const char lb = (b == '\\') ? '/' : lowerAscii (b);
            return la == lb;
        }

        bool isWordChar (unsigned char c) noexcept
        {
            return std::isalnum (c) != 0 || c == '_' || c == '-' || c == '.' || c >= 0x80;
        }

        /** Sustituye cada aparición de 'what' (comparando como rutas o palabras completas). */
        std::string replaceAll (const std::string& text, const std::string& what, const std::string& with, bool wholeWord)
        {
            if (what.empty())
                return text;
            std::string out;
            out.reserve (text.size());
            std::size_t i = 0;
            while (i < text.size())
            {
                bool match = i + what.size() <= text.size();
                for (std::size_t k = 0; match && k < what.size(); ++k)
                    match = sameChar (text[i + k], what[k]);
                if (match && wholeWord)
                {
                    const bool before = i == 0 || ! isWordChar (static_cast<unsigned char> (text[i - 1]));
                    const std::size_t end = i + what.size();
                    const bool after = end >= text.size() || ! isWordChar (static_cast<unsigned char> (text[end]));
                    match = before && after;
                }
                if (match)
                {
                    out += with;
                    i += what.size();
                }
                else
                    out += text[i++];
            }
            return out;
        }

        std::string trimmed (const std::string& s)
        {
            const auto first = s.find_first_not_of (" \t\r\n");
            if (first == std::string::npos)
                return {};
            const auto last = s.find_last_not_of (" \t\r\n");
            return s.substr (first, last - first + 1);
        }

        std::string formatRate (double rate)
        {
            char buffer[32];
            if (std::abs (rate - std::round (rate / 1000.0) * 1000.0) < 1.0)
                std::snprintf (buffer, sizeof (buffer), "%d kHz", static_cast<int> (std::lround (rate / 1000.0)));
            else
                std::snprintf (buffer, sizeof (buffer), "%.1f kHz", rate / 1000.0);
            return buffer;
        }
    }

    bool Hardware::empty() const noexcept
    {
        return cpu.empty() && logicalCores == 0 && memoryMb == 0 && display.empty() && audioDevice.empty() && audioType.empty();
    }

    std::string anonymize (const std::string& text, const std::vector<std::string>& homeFolders,
                           const std::string& userName, const std::string& computerName)
    {
        std::string out = text;
        // Las rutas más largas primero (una puede contener a otra)
        auto folders = homeFolders;
        std::sort (folders.begin(), folders.end(), [] (const std::string& a, const std::string& b) { return a.size() > b.size(); });
        for (auto folder : folders)
        {
            while (! folder.empty() && (folder.back() == '/' || folder.back() == '\\'))
                folder.pop_back();
            if (folder.size() >= 3)
                out = replaceAll (out, folder, "~", false);
        }
        if (userName.size() >= 3)
            out = replaceAll (out, userName, "<usuario>", true);
        if (computerName.size() >= 3)
            out = replaceAll (out, computerName, "<equipo>", true);
        return out;
    }

    std::string buildReport (const ReportInput& in, const ReportLabels& l)
    {
        std::ostringstream s;
        s << l.title << "\n\n";
        s << l.version << ": " << (in.version.empty() ? "?" : in.version) << "\n";
        if (! in.system.empty())
            s << l.system << ": " << in.system << "\n";
        if (! in.language.empty())
            s << l.language << ": " << in.language << "\n";

        s << "\n## " << l.whatHappened << "\n";
        const auto description = trimmed (in.description);
        s << (description.empty() ? l.noDescription : description) << "\n";

        if (in.unexpectedClose)
        {
            s << "\n## " << l.unexpectedClose << "\n";
            if (! in.closeTime.empty())
                s << "(" << l.sessionStarted << ": " << in.closeTime << ")\n";
            const auto details = trimmed (in.crashDetails);
            if (! details.empty())
                s << l.crashDetails << ":\n" << details << "\n";
        }

        if (in.includeHardware && ! in.hardware.empty())
        {
            const auto& h = in.hardware;
            s << "\n## " << l.hardware << "\n";
            if (! h.cpu.empty() || h.logicalCores > 0)
            {
                s << l.cpu << ": " << (h.cpu.empty() ? "?" : h.cpu);
                if (h.logicalCores > 0)
                {
                    s << " (" << h.logicalCores << " " << l.cores;
                    if (h.physicalCores > 0 && h.physicalCores != h.logicalCores)
                        s << ", " << h.physicalCores << " " << l.physical;
                    s << ")";
                }
                s << "\n";
            }
            if (h.memoryMb > 0)
            {
                char gb[32];
                std::snprintf (gb, sizeof (gb), "%.1f GB", h.memoryMb / 1024.0);
                s << l.memory << ": " << gb << "\n";
            }
            if (! h.display.empty())
                s << l.display << ": " << h.display << "\n";
            if (! h.audioDevice.empty() || ! h.audioType.empty())
            {
                s << l.audio << ": " << h.audioType;
                if (! h.audioDevice.empty())
                    s << (h.audioType.empty() ? "" : " · ") << h.audioDevice;
                if (h.sampleRate > 0.0)
                    s << ", " << formatRate (h.sampleRate);
                if (h.bufferSize > 0)
                    s << ", " << h.bufferSize << " " << l.samples;
                if (h.inputChannels > 0 || h.outputChannels > 0)
                    s << ", " << h.inputChannels << " " << l.inputs << " / " << h.outputChannels << " " << l.outputs;
                s << "\n";
            }
        }

        s << "\n## " << l.log << "\n";
        const auto log = trimmed (in.log);
        s << (log.empty() ? l.emptyLog : log) << "\n";
        return s.str();
    }

    std::string percentEncode (const std::string& text)
    {
        static const char* hex = "0123456789ABCDEF";
        std::string out;
        out.reserve (text.size() * 3);
        for (const char ch : text)
        {
            const auto c = static_cast<unsigned char> (ch);
            if (std::isalnum (c) != 0 && c < 0x80)
                out += ch;
            else if (c == '-' || c == '.' || c == '_' || c == '~')
                out += ch;
            else
            {
                out += '%';
                out += hex[c >> 4];
                out += hex[c & 0x0F];
            }
        }
        return out;
    }

    std::string fitEncoded (const std::string& text, std::size_t maxEncoded, const std::string& marker)
    {
        if (percentEncode (text).size() <= maxEncoded)
            return text;
        const std::string joint = "\n" + marker + "\n";
        const std::size_t jointSize = percentEncode (joint).size();
        if (maxEncoded <= jointSize)
            return {};
        // Búsqueda del número de bytes que cabe: 40 % para el principio, 60 % para el final
        std::size_t low = 0, high = text.size();
        std::string best;
        while (low <= high)
        {
            const std::size_t keep = (low + high) / 2;
            const std::size_t head = safeCut (text, keep * 2 / 5);
            const std::size_t tailFrom = safeStart (text, text.size() - (keep - std::min (keep, keep * 2 / 5)));
            const std::string candidate = text.substr (0, head) + joint + text.substr (std::max (tailFrom, head));
            if (percentEncode (candidate).size() <= maxEncoded)
            {
                best = candidate;
                low = keep + 1;
            }
            else
            {
                if (keep == 0)
                    break;
                high = keep - 1;
            }
        }
        return best.empty() ? marker.substr (0, safeCut (marker, maxEncoded / 3)) : best;
    }

    std::string mailtoUrl (const std::string& address, const std::string& subject, const std::string& body,
                           std::size_t maxLength, const std::string& cutMarker)
    {
        const std::string start = "mailto:" + address + "?subject=" + percentEncode (subject) + "&body=";
        if (start.size() >= maxLength)
            return "mailto:" + address;
        return start + percentEncode (fitEncoded (body, maxLength - start.size(), cutMarker));
    }

    std::string githubIssueUrl (const std::string& repository, const std::string& title, const std::string& body,
                                std::size_t maxLength, const std::string& cutMarker)
    {
        const std::string start = "https://github.com/" + repository + "/issues/new?title=" + percentEncode (title) + "&body=";
        if (start.size() >= maxLength)
            return "https://github.com/" + repository + "/issues/new";
        return start + percentEncode (fitEncoded (body, maxLength - start.size(), cutMarker));
    }

    std::string tailOf (const std::string& log, std::size_t maxLines, std::size_t maxBytes)
    {
        std::size_t end = log.size();                       // sin los saltos de línea finales
        while (end > 0 && (log[end - 1] == '\n' || log[end - 1] == '\r'))
            --end;
        std::size_t from = 0;
        std::size_t pos = end;
        for (std::size_t count = 0; count < maxLines && pos > 0; ++count)
        {
            const auto nl = log.rfind ('\n', pos - 1);
            if (nl == std::string::npos)
            {
                from = 0;
                pos = 0;
                break;
            }
            from = nl + 1;
            pos = nl;
        }
        if (maxLines == 0)
            from = end;
        if (end - from > maxBytes)
            from = safeStart (log, end - maxBytes);
        return log.substr (from, end - from);
    }
}
