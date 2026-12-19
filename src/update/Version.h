#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace amt::update
{
    /** Versión semántica mayor.menor.parche. */
    using Version = std::array<int, 3>;

    /** "0.5.0", "v1.2.3" o "1.2" (parche 0). Nada si no es una versión. */
    std::optional<Version> parseVersion (std::string_view text);

    /** <0 si a es anterior a b, 0 si son iguales, >0 si a es posterior. */
    int compareVersions (const Version& a, const Version& b) noexcept;

    std::string toString (const Version& v);

    /**
        Busca la huella SHA-256 de un archivo en el texto de un SHA256SUMS
        (líneas "huella  nombre" o "huella *nombre"). Devuelve la huella en minúsculas o vacío.
    */
    std::string findChecksum (std::string_view sumsFile, std::string_view fileName);

    /** "sha256:abcd..." (campo digest de GitHub) → "abcd..." si es una huella válida; vacío si no. */
    std::string checksumFromDigest (std::string_view digest);
}
