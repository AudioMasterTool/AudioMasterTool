#include "convert/OutputNaming.h"

namespace amt::convert
{
    std::string numberedFileName (const std::string& stem, const std::string& extensionWithDot, int n)
    {
        return stem + " (" + std::to_string (n) + ")" + extensionWithDot;
    }

    NamingResult chooseOutputName (const std::string& stem,
                                   const std::string& extensionWithDot,
                                   ConflictPolicy policy,
                                   const std::function<bool (const std::string&)>& existsOnDisk,
                                   const std::function<bool (const std::string&)>& mustAvoid)
    {
        NamingResult result;
        const auto plain = stem + extensionWithDot;

        if (! mustAvoid (plain))
        {
            if (! existsOnDisk (plain))
            {
                result.kind = NamingResult::Kind::use;
                result.fileName = plain;
                return result;
            }

            if (policy == ConflictPolicy::overwrite)
            {
                result.kind = NamingResult::Kind::use;
                result.fileName = plain;
                result.replacesExisting = true;
                return result;
            }

            if (policy == ConflictPolicy::skip)
            {
                result.kind = NamingResult::Kind::skip;
                result.fileName = plain;
                return result;
            }
        }

        for (int n = 1; n <= maxRenameAttempts; ++n)
        {
            auto candidate = numberedFileName (stem, extensionWithDot, n);
            if (! mustAvoid (candidate) && ! existsOnDisk (candidate))
            {
                result.kind = NamingResult::Kind::use;
                result.fileName = std::move (candidate);
                return result;
            }
        }

        result.kind = NamingResult::Kind::failed;
        return result;
    }
}
