#include "update/Version.h"

#include <algorithm>
#include <cctype>

namespace amt::update
{
    namespace
    {
        bool isHex64 (std::string_view s)
        {
            return s.size() == 64 && std::all_of (s.begin(), s.end(), [] (char c)
            {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            });
        }

        std::string lower (std::string_view s)
        {
            std::string r (s);
            std::transform (r.begin(), r.end(), r.begin(), [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });
            return r;
        }
    }

    std::optional<Version> parseVersion (std::string_view text)
    {
        if (! text.empty() && (text.front() == 'v' || text.front() == 'V'))
            text.remove_prefix (1);
        if (text.empty())
            return std::nullopt;

        Version v { 0, 0, 0 };
        int part = 0;
        int digits = 0;
        for (char c : text)
        {
            if (c >= '0' && c <= '9')
            {
                if (++digits > 6)
                    return std::nullopt;
                v[static_cast<size_t> (part)] = v[static_cast<size_t> (part)] * 10 + (c - '0');
            }
            else if (c == '.' && digits > 0 && part < 2)
            {
                ++part;
                digits = 0;
            }
            else
            {
                return std::nullopt;
            }
        }
        if (digits == 0 || part < 1)
            return std::nullopt;
        return v;
    }

    int compareVersions (const Version& a, const Version& b) noexcept
    {
        for (size_t i = 0; i < 3; ++i)
            if (a[i] != b[i])
                return a[i] < b[i] ? -1 : 1;
        return 0;
    }

    std::string toString (const Version& v)
    {
        return std::to_string (v[0]) + "." + std::to_string (v[1]) + "." + std::to_string (v[2]);
    }

    std::string findChecksum (std::string_view sums, std::string_view fileName)
    {
        size_t start = 0;
        while (start < sums.size())
        {
            auto end = sums.find ('\n', start);
            if (end == std::string_view::npos)
                end = sums.size();
            auto line = sums.substr (start, end - start);
            start = end + 1;

            while (! line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.remove_suffix (1);
            const auto space = line.find (' ');
            if (space == std::string_view::npos)
                continue;
            const auto hash = lower (line.substr (0, space));
            auto name = line.substr (space);
            while (! name.empty() && (name.front() == ' ' || name.front() == '*'))
                name.remove_prefix (1);
            if (name == fileName && isHex64 (hash))
                return hash;
        }
        return {};
    }

    std::string checksumFromDigest (std::string_view digest)
    {
        constexpr std::string_view prefix = "sha256:";
        if (digest.substr (0, prefix.size()) != prefix)
            return {};
        const auto hash = lower (digest.substr (prefix.size()));
        return isHex64 (hash) ? hash : std::string();
    }
}
