#include "i18n/I18n.h"

#include <atomic>
#include <cstring>
#include <string_view>
#include <unordered_map>

namespace amt::i18n
{
    namespace
    {
        struct Hash
        {
            using is_transparent = void;
            std::size_t operator() (std::string_view s) const noexcept { return std::hash<std::string_view>{} (s); }
        };

        std::atomic<Language> current { Language::spanish };

        std::unordered_map<std::string, std::string, Hash, std::equal_to<>>& table()
        {
            static std::unordered_map<std::string, std::string, Hash, std::equal_to<>> map;
            return map;
        }
    }

    void setLanguage (Language language) noexcept { current.store (language); }
    Language getLanguage() noexcept { return current.load(); }

    const char* languageCode (Language language) noexcept
    {
        return language == Language::english ? "en" : "es";
    }

    Language languageFromCode (const std::string& code) noexcept
    {
        if (code.size() >= 2 && (code[0] == 'e' || code[0] == 'E') && (code[1] == 's' || code[1] == 'S')
            && (code.size() == 2 || code[2] == '-' || code[2] == '_'))
            return Language::spanish;
        return Language::english;
    }

    void addTranslation (const std::string& spanish, const std::string& translated)
    {
        if (! spanish.empty() && ! translated.empty())
            table()[spanish] = translated;
    }

    void clearTranslations() { table().clear(); }
    std::size_t translationCount() noexcept { return table().size(); }

    const char* tr (const char* spanish) noexcept
    {
        if (spanish == nullptr || *spanish == 0 || current.load() == Language::spanish)
            return spanish;
        const auto& map = table();
        if (const auto it = map.find (std::string_view (spanish)); it != map.end())
            return it->second.c_str();
        return spanish;
    }

    const char* trc (const char* context, const char* spanish) noexcept
    {
        if (context == nullptr || spanish == nullptr || *spanish == 0 || current.load() == Language::spanish)
            return spanish;
        // Clave "contexto|texto" en un búfer de la pila: sin reservar memoria
        char key[256];
        const auto contextLength = std::strlen (context), textLength = std::strlen (spanish);
        if (contextLength + 1 + textLength < sizeof (key))
        {
            std::memcpy (key, context, contextLength);
            key[contextLength] = '|';
            std::memcpy (key + contextLength + 1, spanish, textLength + 1);
            const auto& map = table();
            if (const auto it = map.find (std::string_view (key, contextLength + 1 + textLength)); it != map.end())
                return it->second.c_str();
        }
        return tr (spanish);
    }

    std::string tr (const std::string& spanish)
    {
        if (spanish.empty() || current.load() == Language::spanish)
            return spanish;
        const auto& map = table();
        if (const auto it = map.find (std::string_view (spanish)); it != map.end())
            return it->second;
        return spanish;
    }
}
