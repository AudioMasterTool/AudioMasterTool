#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace amt::update
{
    /**
        Firma de las versiones publicadas (Ed25519, con Monocypher).

        Lo que se firma no es el zip entero sino una línea que dice qué paquete es y cuál es su
        huella SHA-256: «AudioMasterTool <nombre del paquete> sha256:<64 cifras>». Quien tenga la
        clave privada (el secreto de GitHub Actions) es el único que puede publicar una versión que
        el programa acepte; si alguien cambia el paquete o la huella de la release, la firma no vale.
    */
    using PublicKey = std::array<std::uint8_t, 32>;
    using SecretKey = std::array<std::uint8_t, 64>;
    using SignatureBytes = std::array<std::uint8_t, 64>;

    struct KeyPair
    {
        PublicKey publicKey {};
        SecretKey secretKey {};
    };

    /** Par de claves a partir de 32 bytes aleatorios (la semilla se borra de la memoria). */
    KeyPair keyPairFromSeed (std::array<std::uint8_t, 32> seed);

    /** Línea que se firma para un paquete. 'sha256Hex' en minúsculas o mayúsculas. */
    std::string signedStatement (std::string_view packageName, std::string_view sha256Hex);

    SignatureBytes sign (const SecretKey& secretKey, std::string_view message);
    bool verify (const PublicKey& publicKey, std::string_view message, const SignatureBytes& signature);

    // --- Texto ----------------------------------------------------------------------------
    std::string toHex (const std::uint8_t* data, std::size_t size);
    /** Hexadecimal de exactamente N bytes (admite espacios y saltos de línea alrededor). */
    template <std::size_t N>
    std::optional<std::array<std::uint8_t, N>> fromHex (std::string_view text);

    std::optional<PublicKey> parsePublicKey (std::string_view hex);
    std::optional<SecretKey> parseSecretKey (std::string_view hex);
    std::optional<SignatureBytes> parseSignature (std::string_view hex);
}
