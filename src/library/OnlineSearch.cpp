#include "library/OnlineSearch.h"
#include "i18n/I18n.h"

namespace amt::library::online
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        const char* const apiHeaders = "Accept: application/vnd.github+json\r\n"
                                       "X-GitHub-Api-Version: 2022-11-28\r\n"
                                       "User-Agent: AudioMasterTool\r\n";

        juce::String httpGet (const juce::URL& url, const juce::String& headers, int& status, juce::StringPairArray* responseHeaders = nullptr)
        {
            status = 0;
            juce::StringPairArray unused;
            const auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                     .withExtraHeaders (headers)
                                     .withConnectionTimeoutMs (15000)
                                     .withNumRedirectsToFollow (5)
                                     .withStatusCode (&status)
                                     .withResponseHeaders (responseHeaders != nullptr ? responseHeaders : &unused);

            auto stream = url.createInputStream (options);
            if (stream == nullptr)
                return {};
            // Las respuestas de la API son pequeñas; se limita por seguridad.
            juce::MemoryOutputStream out;
            out.writeFromInputStream (*stream, 4 * 1024 * 1024);
            return out.toUTF8();
        }

        juce::String errorForStatus (int status)
        {
            if (status == 0)
                return u ("No se pudo conectar con GitHub. Comprueba la conexión a Internet.");
            if (status == 403 || status == 429)
                return u ("GitHub limita las búsquedas sin cuenta (unas pocas por minuto). Espera un minuto y vuelve a intentarlo.");
            if (status == 422)
                return u ("GitHub no ha aceptado la búsqueda. Prueba con otras palabras.");
            return u ("GitHub respondió con el código ") + juce::String (status) + ".";
        }
    }

    juce::String cleanQuery (const juce::String& query)
    {
        juce::String result;
        for (auto ch : query)
        {
            if (juce::CharacterFunctions::isLetterOrDigit (ch))
                result += ch;
            else if (! result.endsWithChar (' '))
                result += ' ';
        }
        return result.trim().substring (0, 80);
    }

    Outcome parseSearchResponse (const juce::String& json, Kind kind)
    {
        Outcome outcome;
        const auto parsed = juce::JSON::parse (json);
        if (! parsed.isObject())
        {
            outcome.error = u ("Respuesta de GitHub no válida.");
            return outcome;
        }

        outcome.totalCount = static_cast<int> (parsed.getProperty ("total_count", 0));
        const auto* items = parsed.getProperty ("items", {}).getArray();
        if (items == nullptr)
            return outcome;

        for (const auto& repo : *items)
        {
            const auto fullName = repo.getProperty ("full_name", {}).toString().toStdString();
            if (! isValidRepositoryName (fullName) || static_cast<bool> (repo.getProperty ("private", false)))
                continue;

            ContentItem item;
            item.fromSearch = true;
            item.kind = ContentKind::sampleRepository;
            item.repository = fullName;
            item.id = "gh-" + makeContentId (fullName);
            item.name = repo.getProperty ("name", {}).toString().toStdString();
            item.description = repo.getProperty ("description", {}).toString().substring (0, 300).toStdString();
            item.branch = repo.getProperty ("default_branch", "main").toString().toStdString();
            item.homepage = "https://github.com/" + fullName;
            item.author = repo.getProperty ("owner", {}).getProperty ("login", {}).toString().toStdString();
            item.category = kind == Kind::sfz ? "SFZ (GitHub)" : "SoundFont (GitHub)";
            const auto sizeKb = static_cast<juce::int64> (repo.getProperty ("size", 0));
            if (sizeKb < 64)
                continue;   // demasiado pequeño para traer muestras (suelen ser solo presets o código)
            item.approxBytes = static_cast<std::uint64_t> (std::max<juce::int64> (1, sizeKb)) * 1024ull;

            const auto license = repo.getProperty ("license", {});
            const auto spdx = license.isObject() ? license.getProperty ("spdx_id", {}).toString() : juce::String();
            const auto licenseName = license.isObject() ? license.getProperty ("name", {}).toString() : juce::String();
            item.use = licenseUseForSpdx (spdx.toStdString());
            item.license = spdx.isEmpty() || spdx == "NOASSERTION"
                               ? (licenseName.isNotEmpty() && licenseName != "Other" ? licenseName.toStdString() : std::string ("Sin licencia declarada"))
                               : spdx.toStdString();
            item.licenseUrl = item.homepage;
            item.licenseNotes = "Licencia según GitHub, sin revisar a mano: compruébala en la página del repositorio.";

            if (item.branch.empty() || item.branch.find_first_of (" \\?#") != std::string::npos)
                continue;

            outcome.items.push_back (std::move (item));
        }
        return outcome;
    }

    Outcome search (const juce::String& query, Kind kind)
    {
        Outcome outcome;
        const auto words = cleanQuery (query);
        const juce::String keyword = kind == Kind::sfz ? "sfz" : "soundfont";
        const auto q = (words.isNotEmpty() ? words + " " : juce::String()) + keyword + " in:name,description,topics";

        const auto url = juce::URL ("https://api.github.com/search/repositories")
                             .withParameter ("q", q)
                             .withParameter ("sort", "stars")
                             .withParameter ("order", "desc")
                             .withParameter ("per_page", "30");
        int status = 0;
        const auto body = httpGet (url, apiHeaders, status);
        if (status != 200)
        {
            outcome.error = errorForStatus (status);
            return outcome;
        }
        return parseSearchResponse (body, kind);
    }

    std::string resolveCommit (const std::string& repository, const std::string& branch, juce::String& error)
    {
        if (! isValidRepositoryName (repository) || branch.empty() || branch.find_first_of (" \\?#") != std::string::npos)
        {
            error = u ("Repositorio no válido.");
            return {};
        }

        const auto url = juce::URL ("https://api.github.com/repos/" + juce::String (repository) + "/commits/"
                                    + juce::URL::addEscapeChars (juce::String (branch), true));
        int status = 0;
        const auto body = httpGet (url, "Accept: application/vnd.github.sha\r\nUser-Agent: AudioMasterTool\r\n", status).trim();
        if (status != 200)
        {
            error = errorForStatus (status);
            return {};
        }
        const auto sha = body.toLowerCase().toStdString();
        if (! isCommitHash (sha))
        {
            error = u ("GitHub no devolvió un commit válido.");
            return {};
        }
        return sha;
    }
}
